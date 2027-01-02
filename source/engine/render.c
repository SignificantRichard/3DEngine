#include "render.h"

#define NEAR_PLANE 0.1f
#define FAR_PLANE  1000.0f
#define FOV_DEG    70.0f
#define DEG2RAD    0.01745329251994329577f

typedef struct {
    int index;
    float distSq;
} AlphaDrawItem;

static float meshAlpha(const Mesh* mesh) {
    if (!mesh) return 1.0f;
    return (mesh->alpha > 0.0f) ? mesh->alpha : 1.0f;
}

static int compareAlphaBackToFront(const void* a, const void* b) {
    const AlphaDrawItem* da = (const AlphaDrawItem*)a;
    const AlphaDrawItem* db = (const AlphaDrawItem*)b;
    if (da->distSq < db->distSq) return 1;
    if (da->distSq > db->distSq) return -1;
    return 0;
}

void uploadWorldMeshesToGPU(World* world, SDL_GPUDevice* device) {
    if (!world || !device || world->worldSize <= 0) return;

    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device);
    if (!cmd) {
        fprintf(stderr, "Failed to acquire command buffer for mesh upload: %s\n", SDL_GetError());
        return;
    }

    SDL_GPUCopyPass* copyPass = SDL_BeginGPUCopyPass(cmd);
    if (!copyPass) {
        fprintf(stderr, "Failed to begin copy pass for mesh upload: %s\n", SDL_GetError());
        SDL_CancelGPUCommandBuffer(cmd);
        return;
    }

    for (int i = 0; i < world->worldSize; i++) {
        Mesh* m = &world->meshes[i];
        if (!m->gpuVertices && m->faceAmount > 0) {
            buildMeshGpuVertices(m);
        }
        uploadMeshToGPU(m, device, copyPass);
    }

    SDL_EndGPUCopyPass(copyPass);
    SDL_SubmitGPUCommandBuffer(cmd);
    SDL_WaitForGPUIdle(device);
}

void releaseWorldGPUBuffers(World* world, SDL_GPUDevice* device) {
    if (!world || !device) return;
    for (int i = 0; i < world->worldSize; i++) {
        if (world->meshes[i].gpuVertexBuffer) {
            SDL_ReleaseGPUBuffer(device, world->meshes[i].gpuVertexBuffer);
            world->meshes[i].gpuVertexBuffer = NULL;
        }
    }
}

static Mat4 mat4Identity(void) {
    Mat4 out = {0};
    out.m[0]  = 1.0f;
    out.m[5]  = 1.0f;
    out.m[10] = 1.0f;
    out.m[15] = 1.0f;
    return out;
}

static Mat4 mat4Multiply(Mat4 a, Mat4 b) {
    Mat4 out = {0};
    for (int col = 0; col < 4; col++) {
        for (int row = 0; row < 4; row++) {
            out.m[col * 4 + row] =
                a.m[0 * 4 + row] * b.m[col * 4 + 0] +
                a.m[1 * 4 + row] * b.m[col * 4 + 1] +
                a.m[2 * 4 + row] * b.m[col * 4 + 2] +
                a.m[3 * 4 + row] * b.m[col * 4 + 3];
        }
    }
    return out;
}

static Mat4 mat4Translate(float x, float y, float z) {
    Mat4 out = mat4Identity();
    out.m[12] = x;
    out.m[13] = y;
    out.m[14] = z;
    return out;
}

static Mat4 mat4Scale(float s) {
    Mat4 out = {0};
    out.m[0]  = s;
    out.m[5]  = s;
    out.m[10] = s;
    out.m[15] = 1.0f;
    return out;
}

static Mat4 mat4RotateXYZ(Vector rot) {
    float cx = cosf(rot.x), sx = sinf(rot.x);
    float cy = cosf(rot.y), sy = sinf(rot.y);
    float cz = cosf(rot.z), sz = sinf(rot.z);

    Mat4 rx = mat4Identity();
    rx.m[5]  = cx;  rx.m[9]  = -sx;
    rx.m[6]  = sx;  rx.m[10] = cx;

    Mat4 ry = mat4Identity();
    ry.m[0]  = cy;  ry.m[8]  = sy;
    ry.m[2]  = -sy; ry.m[10] = cy;

    Mat4 rz = mat4Identity();
    rz.m[0]  = cz;  rz.m[4]  = -sz;
    rz.m[1]  = sz;  rz.m[5]  = cz;

    return mat4Multiply(rz, mat4Multiply(ry, rx));
}

static Mat4 mat4InverseRotateXYZ(Vector rot) {
    float cx = cosf(-rot.x), sx = sinf(-rot.x);
    float cy = cosf(-rot.y), sy = sinf(-rot.y);
    float cz = cosf(-rot.z), sz = sinf(-rot.z);

    Mat4 rx = mat4Identity();
    rx.m[5]  = cx;  rx.m[9]  = -sx;
    rx.m[6]  = sx;  rx.m[10] = cx;

    Mat4 ry = mat4Identity();
    ry.m[0]  = cy;  ry.m[8]  = sy;
    ry.m[2]  = -sy; ry.m[10] = cy;

    Mat4 rz = mat4Identity();
    rz.m[0]  = cz;  rz.m[4]  = -sz;
    rz.m[1]  = sz;  rz.m[5]  = cz;

    return mat4Multiply(rx, mat4Multiply(ry, rz));
}

static Mat4 buildModelMatrix(const Mesh* mesh) {
    Mat4 t = mat4Translate(mesh->position.x, mesh->position.y, mesh->position.z);
    Mat4 r = mat4RotateXYZ(mesh->rotation);
    Mat4 s = mat4Scale(mesh->scale != 0.0f ? mesh->scale : 1.0f);
    return mat4Multiply(t, mat4Multiply(r, s));
}

static Mat4 buildViewMatrix(Camera camera) {
    Mat4 r = mat4InverseRotateXYZ(camera.rotation);
    Mat4 t = mat4Translate(-camera.position.x, -camera.position.y, -camera.position.z);
    return mat4Multiply(r, t);
}

static Mat4 buildPerspectiveMatrix(float fovDeg, float aspect, float nearZ, float farZ) {
    float f = 1.0f / tanf((fovDeg * DEG2RAD) * 0.5f);
    float rangeInv = 1.0f / (nearZ - farZ);

    Mat4 out = {0};
    out.m[0]  = f / aspect;
    out.m[5]  = f;
    out.m[10] = farZ * rangeInv;
    out.m[11] = -1.0f;
    out.m[14] = nearZ * farZ * rangeInv;
    return out;
}

static Mat4 buildLookAtMatrix(Vector eye, Vector target, Vector up) {
    Vector f = target;
    vectorSub(&f, &eye);
    normalizeVector(&f);

    Vector s = cross(f, up);
    normalizeVector(&s);

    Vector u = cross(s, f);

    Mat4 out = mat4Identity();
    out.m[0]  = s.x;  out.m[4]  = s.y;  out.m[8]  = s.z;
    out.m[1]  = u.x;  out.m[5]  = u.y;  out.m[9]  = u.z;
    out.m[2]  = -f.x; out.m[6]  = -f.y; out.m[10] = -f.z;
    out.m[12] = -dot(s, eye);
    out.m[13] = -dot(u, eye);
    out.m[14] =  dot(f, eye);
    return out;
}

static Mat4 buildOrthoMatrix(float left, float right, float bottom, float top,
                             float nearZ, float farZ) {
    Mat4 out = {0};
    out.m[0]  = 2.0f / (right - left);
    out.m[5]  = 2.0f / (top - bottom);
    out.m[10] = -1.0f / (farZ - nearZ);
    out.m[12] = -(right + left) / (right - left);
    out.m[13] = -(top + bottom) / (top - bottom);
    out.m[14] = -nearZ / (farZ - nearZ);
    out.m[15] = 1.0f;
    return out;
}

static Mat4 buildLightViewProj(Vector focusPos, Vector lightDir) {
    Vector dir = lightDir;
    normalizeVector(&dir);

    const float orthoSize = 120.0f;
    const float eyeDist   = 160.0f;
    const float nearZ     = 1.0f;
    const float farZ      = 400.0f;

    Vector eye = createVector(
        focusPos.x + dir.x * eyeDist,
        focusPos.y + dir.y * eyeDist,
        focusPos.z + dir.z * eyeDist
    );
    Vector up = (fabsf(dir.y) > 0.99f)
        ? createVector(0.0f, 0.0f, 1.0f)
        : createVector(0.0f, 1.0f, 0.0f);

    Mat4 view = buildLookAtMatrix(eye, focusPos, up);
    Mat4 proj = buildOrthoMatrix(-orthoSize, orthoSize, -orthoSize, orthoSize, nearZ, farZ);
    return mat4Multiply(proj, view);
}

static SDL_GPUShader* loadSpirvShader(SDL_GPUDevice* device, const char* path,
    SDL_GPUShaderStage stage,
    Uint32 uniformBuffers, Uint32 samplers) {
    size_t size = 0;
    void* code = SDL_LoadFile(path, &size);
    if (!code || size == 0) {
        fprintf(stderr, "Failed to load shader file: %s\n", path);
        if (code) SDL_free(code);
        return NULL;
    }

    SDL_GPUShaderCreateInfo info = {0};
    info.code = (const Uint8*)code;
    info.code_size = size;
    info.entrypoint = "main";
    info.format = SDL_GPU_SHADERFORMAT_SPIRV;
    info.stage = stage;
    info.num_uniform_buffers = uniformBuffers;
    info.num_samplers = samplers;

    SDL_GPUShader* shader = SDL_CreateGPUShader(device, &info);
    SDL_free(code);

    if (!shader) {
        fprintf(stderr, "Failed to create GPU shader (%s): %s\n", path, SDL_GetError());
    }
    return shader;
}

static SDL_GPUTextureFormat chooseDepthFormat(SDL_GPUDevice* device) {
    if (SDL_GPUTextureSupportsFormat(device, SDL_GPU_TEXTUREFORMAT_D32_FLOAT,
            SDL_GPU_TEXTURETYPE_2D,
            SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET)) {
        return SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    }
    return SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT;
}

bool ensureDepthTexture(Renderer* r, Uint32 width, Uint32 height) {
    if (!r || !r->device || width == 0 || height == 0) {
        return false;
    }
    if (r->depthTexture && r->depthWidth == width && r->depthHeight == height) {
        return true;
    }

    if (r->depthTexture) {
        SDL_ReleaseGPUTexture(r->device, r->depthTexture);
        r->depthTexture = NULL;
    }

    SDL_GPUTextureCreateInfo info = {0};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = r->depthFormat;
    info.width = width;
    info.height = height;
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;

    r->depthTexture = SDL_CreateGPUTexture(r->device, &info);
    if (!r->depthTexture) {
        fprintf(stderr, "Failed to create depth texture: %s\n", SDL_GetError());
        return false;
    }

    r->depthWidth = width;
    r->depthHeight = height;
    return true;
}

bool initRenderer(
    Renderer* r,
    SDL_Window* window,
    const char* vertSpvPath,
    const char* fragSpvPath,
    const char* shadowVertSpvPath,
    const char* shadowFragSpvPath
) {
    if (!r || !window) return false;
    memset(r, 0, sizeof(*r));
    r->window = window;

    r->device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, true, NULL);
    if (!r->device) {
        fprintf(stderr, "SDL_CreateGPUDevice failed: %s\n", SDL_GetError());
        return false;
    }

    if (!SDL_ClaimWindowForGPUDevice(r->device, window)) {
        fprintf(stderr, "SDL_ClaimWindowForGPUDevice failed: %s\n", SDL_GetError());
        SDL_DestroyGPUDevice(r->device);
        r->device = NULL;
        return false;
    }

    r->depthFormat = chooseDepthFormat(r->device);

    SDL_GPUSamplerCreateInfo samplerInfo = {0};
    samplerInfo.min_filter = SDL_GPU_FILTER_LINEAR;
    samplerInfo.mag_filter = SDL_GPU_FILTER_LINEAR;
    samplerInfo.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
    samplerInfo.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
    samplerInfo.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
    samplerInfo.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;

    r->sampler = SDL_CreateGPUSampler(r->device, &samplerInfo);
    if (!r->sampler) {
        fprintf(stderr, "SDL_CreateGPUSampler failed: %s\n", SDL_GetError());
        destroyRenderer(r);
        return false;
    }

    SDL_GPUTextureCreateInfo shadowTexInfo = {0};
    shadowTexInfo.type = SDL_GPU_TEXTURETYPE_2D;
    shadowTexInfo.format = r->depthFormat;
    shadowTexInfo.width = SHADOW_MAP_SIZE;
    shadowTexInfo.height = SHADOW_MAP_SIZE;
    shadowTexInfo.layer_count_or_depth = 1;
    shadowTexInfo.num_levels = 1;
    shadowTexInfo.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;

    r->shadowMap = SDL_CreateGPUTexture(r->device, &shadowTexInfo);
    if (!r->shadowMap) {
        fprintf(stderr, "Failed to create shadow map: %s\n", SDL_GetError());
        destroyRenderer(r);
        return false;
    }

    SDL_GPUSamplerCreateInfo shadowSamplerInfo = {0};
    shadowSamplerInfo.min_filter = SDL_GPU_FILTER_LINEAR;
    shadowSamplerInfo.mag_filter = SDL_GPU_FILTER_LINEAR;
    shadowSamplerInfo.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    shadowSamplerInfo.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    shadowSamplerInfo.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    shadowSamplerInfo.enable_compare = true;
    shadowSamplerInfo.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;

    r->shadowSampler = SDL_CreateGPUSampler(r->device, &shadowSamplerInfo);
    if (!r->shadowSampler) {
        fprintf(stderr, "Failed to create shadow sampler: %s\n", SDL_GetError());
        destroyRenderer(r);
        return false;
    }

    SDL_GPUShader* vertShader = loadSpirvShader(r->device, vertSpvPath, SDL_GPU_SHADERSTAGE_VERTEX, 1, 0);
    SDL_GPUShader* fragShader = loadSpirvShader(r->device, fragSpvPath, SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 2);
    SDL_GPUShader* shadowVertShader = loadSpirvShader(r->device, shadowVertSpvPath, SDL_GPU_SHADERSTAGE_VERTEX, 1, 0);
    SDL_GPUShader* shadowFragShader = loadSpirvShader(r->device, shadowFragSpvPath, SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 0);
    if (!vertShader || !fragShader || !shadowVertShader || !shadowFragShader) {
        if (vertShader) SDL_ReleaseGPUShader(r->device, vertShader);
        if (fragShader) SDL_ReleaseGPUShader(r->device, fragShader);
        if (shadowVertShader) SDL_ReleaseGPUShader(r->device, shadowVertShader);
        if (shadowFragShader) SDL_ReleaseGPUShader(r->device, shadowFragShader);
        destroyRenderer(r);
        return false;
    }

    SDL_GPUVertexBufferDescription vbDesc = {0};
    vbDesc.slot = 0;
    vbDesc.pitch = sizeof(GpuVertex);
    vbDesc.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;

    SDL_GPUVertexAttribute attrs[3] = {
        { .location = 0, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, .offset = offsetof(GpuVertex, pos) },
        { .location = 1, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, .offset = offsetof(GpuVertex, normal) },
        { .location = 2, .buffer_slot = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, .offset = offsetof(GpuVertex, uv) }
    };

    SDL_GPUColorTargetDescription colorDesc = {0};
    colorDesc.format = SDL_GetGPUSwapchainTextureFormat(r->device, window);

    SDL_GPUGraphicsPipelineCreateInfo pipeInfo = {0};
    pipeInfo.vertex_shader = vertShader;
    pipeInfo.fragment_shader = fragShader;
    pipeInfo.vertex_input_state.vertex_buffer_descriptions = &vbDesc;
    pipeInfo.vertex_input_state.num_vertex_buffers = 1;
    pipeInfo.vertex_input_state.vertex_attributes = attrs;
    pipeInfo.vertex_input_state.num_vertex_attributes = 3;
    pipeInfo.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pipeInfo.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    pipeInfo.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_BACK;
    pipeInfo.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    pipeInfo.depth_stencil_state.enable_depth_test = true;
    pipeInfo.depth_stencil_state.enable_depth_write = true;
    pipeInfo.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
    pipeInfo.target_info.color_target_descriptions = &colorDesc;
    pipeInfo.target_info.num_color_targets = 1;
    pipeInfo.target_info.has_depth_stencil_target = true;
    pipeInfo.target_info.depth_stencil_format = r->depthFormat;

    r->pipeline = SDL_CreateGPUGraphicsPipeline(r->device, &pipeInfo);

    SDL_GPUVertexAttribute shadowAttr = {
        .location = 0,
        .buffer_slot = 0,
        .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3,
        .offset = offsetof(GpuVertex, pos)
    };

    SDL_GPUGraphicsPipelineCreateInfo shadowPipeInfo = {0};
    shadowPipeInfo.vertex_shader = shadowVertShader;
    shadowPipeInfo.fragment_shader = shadowFragShader;
    shadowPipeInfo.vertex_input_state.vertex_buffer_descriptions = &vbDesc;
    shadowPipeInfo.vertex_input_state.num_vertex_buffers = 1;
    shadowPipeInfo.vertex_input_state.vertex_attributes = &shadowAttr;
    shadowPipeInfo.vertex_input_state.num_vertex_attributes = 1;
    shadowPipeInfo.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    shadowPipeInfo.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    shadowPipeInfo.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_FRONT;
    shadowPipeInfo.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    shadowPipeInfo.depth_stencil_state.enable_depth_test = true;
    shadowPipeInfo.depth_stencil_state.enable_depth_write = true;
    shadowPipeInfo.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
    shadowPipeInfo.target_info.num_color_targets = 0;
    shadowPipeInfo.target_info.has_depth_stencil_target = true;
    shadowPipeInfo.target_info.depth_stencil_format = r->depthFormat;

    r->shadowPipeline = SDL_CreateGPUGraphicsPipeline(r->device, &shadowPipeInfo);

    SDL_GPUColorTargetDescription alphaColorDesc = colorDesc;
    alphaColorDesc.blend_state.enable_blend = true;
    alphaColorDesc.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    alphaColorDesc.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    alphaColorDesc.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
    alphaColorDesc.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    alphaColorDesc.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    alphaColorDesc.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;

    SDL_GPUGraphicsPipelineCreateInfo alphaPipeInfo = pipeInfo;
    alphaPipeInfo.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    alphaPipeInfo.depth_stencil_state.enable_depth_write = false;
    alphaPipeInfo.target_info.color_target_descriptions = &alphaColorDesc;

    r->alphaPipeline = SDL_CreateGPUGraphicsPipeline(r->device, &alphaPipeInfo);

    SDL_ReleaseGPUShader(r->device, vertShader);
    SDL_ReleaseGPUShader(r->device, fragShader);
    SDL_ReleaseGPUShader(r->device, shadowVertShader);
    SDL_ReleaseGPUShader(r->device, shadowFragShader);

    if (!r->pipeline || !r->shadowPipeline || !r->alphaPipeline) {
        fprintf(stderr, "SDL_CreateGPUGraphicsPipeline failed: %s\n", SDL_GetError());
        destroyRenderer(r);
        return false;
    }

    return true;
}

static void renderMeshWithAlpha(Renderer* r, SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass,
                                const Mesh* mesh, const Mat4* viewProj, const Mat4* lightViewProj,
                                AssetManager* assetManager, World* world, float alpha) {
    if (!r || !cmd || !pass || !mesh || !viewProj || !lightViewProj || !assetManager) return;
    if (!mesh->gpuVertexBuffer || mesh->gpuVertexCount <= 0) return;

    int texIdx = lookForImageAsset(assetManager, mesh->texture);
    if (texIdx < 0) return;

    SDL_GPUTexture* gpuTex = assetManager->textures[texIdx].texture;
    if (!gpuTex) return;

    Mat4 model = buildModelMatrix(mesh);
    VertexUniforms vUniforms = {
        .mvp = mat4Multiply(*viewProj, model),
        .model = model,
        .lightSpaceMatrix = *lightViewProj
    };
    SDL_PushGPUVertexUniformData(cmd, 0, &vUniforms, sizeof(vUniforms));

    FragmentUniforms fUniforms = {
        .lightDir = { world->sunDirection.x, world->sunDirection.y, world->sunDirection.z },
        .ambient = 0.2f,
        .alpha = alpha,
        ._pad = { 0.0f, 0.0f, 0.0f }
    };
    SDL_PushGPUFragmentUniformData(cmd, 0, &fUniforms, sizeof(fUniforms));

    SDL_GPUBufferBinding vbBinding = {
        .buffer = mesh->gpuVertexBuffer,
        .offset = 0
    };
    SDL_BindGPUVertexBuffers(pass, 0, &vbBinding, 1);

    SDL_GPUTextureSamplerBinding texBindings[2] = {
        { .texture = gpuTex,       .sampler = r->sampler },
        { .texture = r->shadowMap, .sampler = r->shadowSampler }
    };
    SDL_BindGPUFragmentSamplers(pass, 0, texBindings, 2);

    SDL_DrawGPUPrimitives(pass, (Uint32)mesh->gpuVertexCount, 1, 0, 0);
}

void renderMesh(Renderer* r, SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass,
                const Mesh* mesh, const Mat4* viewProj, const Mat4* lightViewProj,
                AssetManager* assetManager, World* world) {
    renderMeshWithAlpha(r, cmd, pass, mesh, viewProj, lightViewProj,
                        assetManager, world, meshAlpha(mesh));
}

void renderWorld(Renderer* r, World* world, Camera camera, AssetManager* assetManager) {
    SDL_GPUCommandBuffer* cmd = NULL;
    if (beginWorldRender(r, world, camera, assetManager, &cmd, NULL, NULL, NULL) && cmd) {
        SDL_SubmitGPUCommandBuffer(cmd);
    }
}

void destroyRenderer(Renderer* r) {
    if (!r) return;

    if (r->device) {
        SDL_WaitForGPUIdle(r->device);
        if (r->alphaPipeline) SDL_ReleaseGPUGraphicsPipeline(r->device, r->alphaPipeline);
        if (r->shadowPipeline) SDL_ReleaseGPUGraphicsPipeline(r->device, r->shadowPipeline);
        if (r->pipeline) SDL_ReleaseGPUGraphicsPipeline(r->device, r->pipeline);
        if (r->shadowMap) SDL_ReleaseGPUTexture(r->device, r->shadowMap);
        if (r->depthTexture) SDL_ReleaseGPUTexture(r->device, r->depthTexture);
        if (r->shadowSampler) SDL_ReleaseGPUSampler(r->device, r->shadowSampler);
        if (r->sampler) SDL_ReleaseGPUSampler(r->device, r->sampler);
        if (r->window) SDL_ReleaseWindowFromGPUDevice(r->device, r->window);
        SDL_DestroyGPUDevice(r->device);
    }

    memset(r, 0, sizeof(*r));
}

bool beginWorldRender(Renderer* r, World* world, Camera camera, AssetManager* assetManager,
                      SDL_GPUCommandBuffer** outCmd, SDL_GPUTexture** outSwapchain,
                      Uint32* outW, Uint32* outH) {
    if (outCmd) *outCmd = NULL;
    if (outSwapchain) *outSwapchain = NULL;
    if (outW) *outW = 0;
    if (outH) *outH = 0;

    if (!r || !r->device || !r->pipeline || !r->alphaPipeline || !r->shadowPipeline || !world || !assetManager) return false;

    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(r->device);
    if (!cmd) {
        fprintf(stderr, "SDL_AcquireGPUCommandBuffer failed: %s\n", SDL_GetError());
        return false;
    }

    SDL_GPUTexture* swapchainTex = NULL;
    Uint32 w = 0, h = 0;
    if (!SDL_WaitAndAcquireGPUSwapchainTexture(cmd, r->window, &swapchainTex, &w, &h)) {
        fprintf(stderr, "SDL_WaitAndAcquireGPUSwapchainTexture failed: %s\n", SDL_GetError());
        SDL_CancelGPUCommandBuffer(cmd);
        return false;
    }

    if (!swapchainTex || w == 0 || h == 0) {
        SDL_SubmitGPUCommandBuffer(cmd);
        return false;
    }

    if (!ensureDepthTexture(r, w, h)) {
        SDL_CancelGPUCommandBuffer(cmd);
        return false;
    }

    Vector lightDir = world->sunDirection;
    Mat4 lightViewProj = buildLightViewProj(camera.position, lightDir);

    // --- Pass 0: Shadow Map (opaque meshes only) ---
    SDL_GPUDepthStencilTargetInfo shadowDepthTarget = {0};
    shadowDepthTarget.texture = r->shadowMap;
    shadowDepthTarget.load_op = SDL_GPU_LOADOP_CLEAR;
    shadowDepthTarget.store_op = SDL_GPU_STOREOP_STORE;
    shadowDepthTarget.clear_depth = 1.0f;

    SDL_GPURenderPass* shadowPass = SDL_BeginGPURenderPass(cmd, NULL, 0, &shadowDepthTarget);
    if (!shadowPass) {
        fprintf(stderr, "Shadow SDL_BeginGPURenderPass failed: %s\n", SDL_GetError());
        SDL_CancelGPUCommandBuffer(cmd);
        return false;
    }

    SDL_BindGPUGraphicsPipeline(shadowPass, r->shadowPipeline);
    for (int i = 0; i < world->worldSize; i++) {
        const Mesh* mesh = &world->meshes[i];
        if (!mesh->gpuVertexBuffer || mesh->gpuVertexCount <= 0) continue;
        if (meshAlpha(mesh) < 0.999f) continue;

        Mat4 model = buildModelMatrix(mesh);
        ShadowUniforms sUniforms = { .lightMvp = mat4Multiply(lightViewProj, model) };
        SDL_PushGPUVertexUniformData(cmd, 0, &sUniforms, sizeof(sUniforms));

        SDL_GPUBufferBinding vbBinding = { .buffer = mesh->gpuVertexBuffer, .offset = 0 };
        SDL_BindGPUVertexBuffers(shadowPass, 0, &vbBinding, 1);
        SDL_DrawGPUPrimitives(shadowPass, (Uint32)mesh->gpuVertexCount, 1, 0, 0);
    }
    SDL_EndGPURenderPass(shadowPass);

    float aspect = (float)w / (float)h;
    Mat4 view = buildViewMatrix(camera);
    Mat4 proj = buildPerspectiveMatrix(FOV_DEG, aspect, NEAR_PLANE, FAR_PLANE);
    Mat4 viewProj = mat4Multiply(proj, view);

    // Collect and back-to-front sort translucent meshes
    AlphaDrawItem* alphaItems = NULL;
    int alphaCount = 0;
    if (world->worldSize > 0) {
        alphaItems = (AlphaDrawItem*)malloc((size_t)world->worldSize * sizeof(AlphaDrawItem));
        if (alphaItems) {
            for (int i = 0; i < world->worldSize; i++) {
                const Mesh* m = &world->meshes[i];
                float a = meshAlpha(m);
                if (a < 0.999f) {
                    float dx = m->position.x - camera.position.x;
                    float dy = m->position.y - camera.position.y;
                    float dz = m->position.z - camera.position.z;
                    alphaItems[alphaCount].index = i;
                    alphaItems[alphaCount].distSq = dx * dx + dy * dy + dz * dz;
                    alphaCount++;
                }
            }
            if (alphaCount > 1) {
                qsort(alphaItems, (size_t)alphaCount, sizeof(AlphaDrawItem), compareAlphaBackToFront);
            }
        }
    }

    // --- Pass 1: Opaque ---
    SDL_GPUColorTargetInfo opaqueColorTarget = {0};
    opaqueColorTarget.texture = swapchainTex;
    opaqueColorTarget.load_op = SDL_GPU_LOADOP_CLEAR;
    opaqueColorTarget.store_op = SDL_GPU_STOREOP_STORE;
    opaqueColorTarget.clear_color = (SDL_FColor){ 0.08f, 0.09f, 0.12f, 1.0f };

    SDL_GPUDepthStencilTargetInfo opaqueDepthTarget = {0};
    opaqueDepthTarget.texture = r->depthTexture;
    opaqueDepthTarget.load_op = SDL_GPU_LOADOP_CLEAR;
    opaqueDepthTarget.store_op = SDL_GPU_STOREOP_STORE;
    opaqueDepthTarget.clear_depth = 1.0f;

    SDL_GPURenderPass* opaquePass = SDL_BeginGPURenderPass(cmd, &opaqueColorTarget, 1, &opaqueDepthTarget);
    if (!opaquePass) {
        fprintf(stderr, "SDL_BeginGPURenderPass failed: %s\n", SDL_GetError());
        free(alphaItems);
        SDL_CancelGPUCommandBuffer(cmd);
        return false;
    }

    SDL_BindGPUGraphicsPipeline(opaquePass, r->pipeline);
    for (int i = 0; i < world->worldSize; i++) {
        const Mesh* m = &world->meshes[i];
        float a = meshAlpha(m);
        if (a < 0.999f) continue;
        renderMeshWithAlpha(r, cmd, opaquePass, m, &viewProj, &lightViewProj, assetManager, world, 1.0f);
    }
    SDL_EndGPURenderPass(opaquePass);

    // --- Pass 2: Translucent (back-to-front) ---
    if (alphaCount > 0 && alphaItems) {
        SDL_GPUColorTargetInfo alphaColorTarget = {0};
        alphaColorTarget.texture = swapchainTex;
        alphaColorTarget.load_op = SDL_GPU_LOADOP_LOAD;
        alphaColorTarget.store_op = SDL_GPU_STOREOP_STORE;

        SDL_GPUDepthStencilTargetInfo alphaDepthTarget = {0};
        alphaDepthTarget.texture = r->depthTexture;
        alphaDepthTarget.load_op = SDL_GPU_LOADOP_LOAD;
        alphaDepthTarget.store_op = SDL_GPU_STOREOP_DONT_CARE;

        SDL_GPURenderPass* alphaPass = SDL_BeginGPURenderPass(cmd, &alphaColorTarget, 1, &alphaDepthTarget);
        if (!alphaPass) {
            fprintf(stderr, "Alpha SDL_BeginGPURenderPass failed: %s\n", SDL_GetError());
            free(alphaItems);
            SDL_CancelGPUCommandBuffer(cmd);
            return false;
        }

        SDL_BindGPUGraphicsPipeline(alphaPass, r->alphaPipeline);
        for (int i = 0; i < alphaCount; i++) {
            const Mesh* m = &world->meshes[alphaItems[i].index];
            renderMeshWithAlpha(r, cmd, alphaPass, m, &viewProj, &lightViewProj,
                                assetManager, world, meshAlpha(m));
        }
        SDL_EndGPURenderPass(alphaPass);
    }

    free(alphaItems);

    if (outCmd) *outCmd = cmd;
    if (outSwapchain) *outSwapchain = swapchainTex;
    if (outW) *outW = w;
    if (outH) *outH = h;
    return true;
}
