#ifndef SAMESH_NATIVE_H
#define SAMESH_NATIVE_H
#include <stdint.h>
#ifdef _WIN32
#define SAMESH_API __declspec(dllexport)
#else
#define SAMESH_API
#endif
#ifdef __cplusplus
extern "C" {
#endif
/* Returns 0 on success. out_idx has capacity icount; out_pos has vcount*3,
   out_uv vcount*2 and out_norm vcount*3 capacity when supplied. */
SAMESH_API int samesh_simplify(const float *pos, uint32_t vcount,
    const uint32_t *idx, uint32_t icount, const float *uv,
    const float *normals, uint32_t target_tris, uint32_t flags,
    float max_error, uint32_t *out_idx, uint32_t *out_icount,
    float *out_pos, float *out_uv, float *out_normals, float *out_error);
SAMESH_API const char *samesh_last_error(void);
#ifdef __cplusplus
}
#endif
#endif
