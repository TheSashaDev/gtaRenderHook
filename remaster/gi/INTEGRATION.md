# Интеграция DDGI (точечные хуки)

Ниже приведены отдельные hunks: upstream не изменялся. Строки контекста сверены с
`RayTracingRenderer.cpp` ветки `remaster` (blob `a6061e7c366dbba78e3ba9a1877e754b32e82bb1`).
Путь `src/DDGIPass.cpp` добавьте в ту же цель, что и остальные RT passes.

## 1. Создание

**Уникальный контекст upstream:**
```cpp
    ScopedPointer<RTReflectionRaysPass>    mRTReflectionPass;
    ScopedPointer<DeferredCompositionPass> mDeferredComposePass;
    ScopedPointer<TiledLightCulling>       mTiledLightCulling;
```

Добавьте `class DDGIPass;` рядом с forward declarations и поле
`ScopedPointer<DDGIPass> mDDGIPass;`. После создания `mRTReflectionPass` добавьте:

```cpp
    mDDGIPass = new DDGIPass( DDGIInitParams{
        .Device = Device, .mScene = mSceneDescription,
        .mCamera = rgResourcePool.Get<CameraDescription>(),
        .mSkyCfg = mPrimaryRaysPass->GetSkyCfg(),
        .mWidth = rtx_resolution_w, .mHeight = rtx_resolution_h } );
```

## 2. Место выполнения

DDGI должен видеть уже построенный TLAS и выполняться после primary rays/scene update,
но до deferred composition. Это сохраняет существующий порядок, приведенный ниже:

```cpp
        mSceneDescription->Update();
        mPrimaryRaysPass->Execute( mTLAS, dest, *state.Sky );
        mTiledLightCulling->Execute( dest, state.Lights );
        mRTAOPass->Execute( mTLAS, dest );
```

Hunk после `mRTAOPass->Execute` (или после ReSTIR shadows, если GI должен быть
строго перед composition):

```cpp
        mRTAOPass->Execute( mTLAS, dest );
        mRestirShadowsPass->Execute( mTLAS, state.Lights.PointLights.Size(),
                                     dest );
        mDDGIPass->Execute( mTLAS, dest );
        // The denoiser toggle changes which shadow view has to be composed.
```

В текущем upstream вызов ReSTIR расположен сразу после AO; допустимо вызвать DDGI
сразу после `mRestirShadowsPass->Execute`, перед `mDeferredComposePass->Execute`.

## 3. Барьеры

`DDGIPass::Execute` делает первый переход всех своих изображений
`Undefined -> General`, затем:

* `RayTracing -> ComputeShader` memory barrier после probe trace;
* `ComputeShader -> ComputeShader` между irradiance/distance/border/relocate/classify;
* последний `ComputeShader -> ComputeShader` barrier для потребителя composition.

Это соответствует существующему barrier-шаблону composition:

```cpp
    vk_cmd->PipelineBarrier(
        { .mSrcStage            = PipelineStage::RayTracing,
          .mDstStage            = PipelineStage::ComputeShader,
          .mImageMemoryBarriers = {
              mOutputBuffer.SetLayout( ImageLayout::General ) } } );
```

Если downstream читает atlas в другом command buffer, добавьте внешний semaphore
dependency от `DDGIPass` и аналогичный `ComputeShader -> ComputeShader` barrier.

## 4. Deferred composition

Другой агент должен внести GI-потребление в shader, а этот hunk намеренно не меняет
upstream `deferred_composition_pass.comp`. Уникальный исходный контекст:

```glsl
        // Diffuse term consists of diffuse lighting, and sky ambient
        vec3 DiffuseTerm = ((Lighting.rgb) + AmbientOcclusion * vSkyLightCol.rgb + vec3(mat_params.a));

        float k_s = MicrofacetFresnel(-ViewDir,Normals, roughness) * specular;
```

Добавьте DDGI atlas descriptors в set 0 (оставляя camera set 1 и scene set 2
без изменений): bindings 9/10 = irradiance, 11/12 = distance, 13 = relocation, 14 = classification, 15 = config UBO.
Перед подключением `ddgi_common.glsl` задайте `DDGI_CONFIG_BINDING 13`,
`DDGI_IRR0_BINDING 9`, `DDGI_IRR1_BINDING 10`, `DDGI_DIST0_BINDING 11`,
`DDGI_DIST1_BINDING 12`; передайте `mDDGIPass->GetIrradianceView(0/1)`,
config UBO и вызовите `DDGIGetIrradiance(WorldPos, Normals, normalize(-ViewDir))`. Замените
только ambient часть на:

```glsl
        vec3 ddgiIrradiance = DDGIGetIrradiance(WorldPos, Normals, normalize(-ViewDir));
        // DDGIGetIrradiance returns physical irradiance E, not radiance.
        // The Lambertian BRDF contributes E / pi; preserve existing albedo
        // and (1 - metallness) factors in the final composition.
        vec3 diffuseAmbient = AmbientOcclusion * (ddgiIrradiance / 3.14159265359);
        vec3 DiffuseTerm = Lighting.rgb + diffuseAmbient + vec3(mat_params.a);
```

В финальном уравнении сохраняйте имеющийся `(1 - metallness)` для diffuse и
`specular_base`/reflection для металлов; это не добавляет diffuse energy на
metalness. Атласы хранят irradiance, нормированную на `pi` (furnace test дает
`L`), поэтому `DDGIGetIrradiance` не должен еще раз умножать ее на `pi`.

## Свет и ограничения

Probe miss использует `SkyCfg`-совместимые sun/sky radiance. Эмиссия mesh добавлена
в closest-hit. Существующие point/street lights пока не прокинуты в DDGI (TODO),
поэтому ночью непрямой вклад от них отсутствует; прямой ReSTIR остается отдельным.
`DDGIGetIrradiance` сейчас получает atlas views через descriptor set 0; set 1 и set
2 должны оставаться ровно существующими camera/scene layout, а set 3 не используется.


## Exact deferred-composition hunk

This hunk targets upstream `shaders/vulkan/engine/deferred_composition_pass.comp`, blob `8ddb0707b748fe4e6a59ba8f8025e81635aadff8`; the source has tabs in the material declarations and no trailing newline. The exact original context is:

```glsl
        vec4 ref_params = imageLoad(tx_refl, pos);
        vec4 mat_params = imageLoad(tx_material_params, pos);

		float specular = mat_params.r;
		float roughness = mat_params.g;
		float metallness = mat_params.b;
        // Diffuse term consists of diffuse lighting, and sky ambient
        vec3 DiffuseTerm = ((Lighting.rgb) + AmbientOcclusion * vSkyLightCol.rgb + vec3(mat_params.a));

		float k_s = MicrofacetFresnel(-ViewDir,Normals, roughness) * specular;
```

Replace only the ambient expression with the following separate hunk (after adding set-0 bindings 9/10 for irradiance, 11/12 for distance, 13 for relocation, 14 for classification, and 15 for the DDGI UBO):

```diff
         // Diffuse term consists of diffuse lighting, and sky ambient
-        vec3 DiffuseTerm = ((Lighting.rgb) + AmbientOcclusion * vSkyLightCol.rgb + vec3(mat_params.a));
+        vec3 ddgiIrradiance = DDGIGetIrradiance(WorldPos, Normals, normalize(-ViewDir));
+        vec3 DiffuseTerm = Lighting.rgb + AmbientOcclusion * (ddgiIrradiance / 3.14159265359) + vec3(mat_params.a);
```

Before including `ddgi_common.glsl`, define `DDGI_CONFIG_BINDING 13`,
`DDGI_IRR0_BINDING 9`, `DDGI_IRR1_BINDING 10`, `DDGI_DIST0_BINDING 11`, and
`DDGI_DIST1_BINDING 12`. Keep the existing final `(1 - metallness)` diffuse factor
and reflection term unchanged.

## Scrolling contract

Call `DDGIPass::ScrollTo(x,y,z)` when the camera volume moves. It snaps the
origins to complete fine-grid cells, increments the scroll epoch, and sets one
fast-converge frame. That frame overwrites every interior texel with zero history
(and therefore clears slots that scrolled in); border, relocation, and
classification are then rebuilt in-order.
