struct hitPayload
{
    vec3 hitValue;
    int  depth;
    vec3 attenuation;
    int  done;
    vec3 rayOrigin;
    vec3 rayDir;
    vec3 materialParams;
    vec4 normalDepth;
};

struct ShadowHitPayload
{
    float hitDistance;
    float velocity;
    float x;
    float y;
    vec4 emission;
};

struct PrimRaysPayload
{
    vec4 albedo;
    vec4 normalDepth;
    vec4 materialParams;
    vec4 motionVectors;
};

struct ReflectionRaysPayload
{
    vec4 reflection_color;
//vec4 refraction_coeff;
};

struct Vertex
{
    vec4 pos;
    vec4 uv;
    vec4 normals;
    vec4 local_motion;
    vec4 weights;
    uint indices;
    uint color;
    uint material;
    float emission;
};


struct sceneDesc
{
    int  objId;
    int  txtOffset;
    int  triCount;
    int  align_b;
    mat4 transfo;
    mat4 transfoIT;
    mat4 prevTransfo;
};

struct MaterialDesc
{
    int albedo_tex;
    int normal_tex;
    int orm_tex;
    int height_tex;
    int spec_tex;
    vec4 factors; // roughness, metallic, AO, normal strength
    vec4 extras;  // height scale, emissive strength, flags, legacy color bits
    vec3 reserved;
};

vec3 srgbToLinear(vec3 value)
{
    vec3 low = value / 12.92;
    vec3 high = pow((value + 0.055) / 1.055, vec3(2.4));
    bvec3 useHigh = greaterThan(value, vec3(0.04045));
    return mix(low, high, vec3(useHigh));
}

vec4 decodeColorTexture(vec4 value)
{
    return vec4(srgbToLinear(clamp(value.rgb, vec3(0.0), vec3(1.0))), value.a);
}

vec4 decodeVertexColor(vec4 value)
{
    return vec4(srgbToLinear(clamp(value.rgb, vec3(0.0), vec3(1.0))), value.a);
}