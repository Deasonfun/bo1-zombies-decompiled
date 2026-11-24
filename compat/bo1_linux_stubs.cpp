/* Linux/mingw-only shims for symbols the MSVC build got from SDK libraries.
 *
 * Nothing here is compiled on Windows (_MSC_VER), so the MSVC build is unchanged.
 */
#if !defined(_MSC_VER)

#include <vpx/vpx_encoder.h>
#include <vpx/vp8cx.h>

/* <intrin.h> (force-included via compat/bo1_msvc_compat.h) turns _ReturnAddress into a macro, but the
 * decompiled code in a couple of TUs calls it as a real symbol. Undo the macro and provide one. */
#ifdef _ReturnAddress
#undef _ReturnAddress
#endif

extern "C"
{
void *_ReturnAddress(void)
{
    return __builtin_return_address(0);
}

/* MSVC CRT: referenced through its dllimport thunk. Behaviour is irrelevant here (it only tweaks
 * abort() reporting), so this is a no-op that reports the previous value as zero. */
static unsigned int __cdecl bo1_set_abort_behavior(unsigned int flags, unsigned int mask)
{
    (void)flags; (void)mask;
    return 0;
}
unsigned int (__cdecl *_imp___set_abort_behavior)(unsigned int, unsigned int) = bo1_set_abort_behavior;

/* ---- Steamworks ---------------------------------------------------------------
 * The steam_api.dll that ships with the retail game is from the 2010 SDK and exports only the flat
 * SteamAPI_* entry points (53 of them); the newer interface-accessor API that this decompilation's
 * wrapper expects (SteamInternal_*) did not exist yet. The flat entry points still link against the
 * real DLL (compat/lib/libsteam_api.a), and these four report "no interface" so Steam features stay
 * offline instead of crashing.
 */
void *__cdecl SteamInternal_ContextInit(void *pContextInitData)
{
    (void)pContextInitData;
    // The SDK accessors are `return *(type*)SteamInternal_ContextInit( s_CallbackCounterAndContext )`,
    // i.e. they dereference the returned pointer -- returning null crashes every SteamUser()/SteamUtils()
    // call site. Hand back a zeroed static context so the interface pointers read back as null and the
    // engine's own `if (SteamUser())` checks take the "no Steam" path.
    static void *s_nullSteamContext[8] = {nullptr, nullptr, nullptr, nullptr,
                                          nullptr, nullptr, nullptr, nullptr};
    return s_nullSteamContext;
}

void *__cdecl SteamInternal_CreateInterface(const char *ver)
{
    (void)ver;
    return nullptr;
}

void *__cdecl SteamInternal_FindOrCreateUserInterface(unsigned int hSteamUser, const char *ver)
{
    (void)hSteamUser; (void)ver;
    return nullptr;
}

void *__cdecl SteamInternal_FindOrCreateGameServerInterface(unsigned int hSteamUser, const char *ver)
{
    (void)hSteamUser; (void)ver;
    return nullptr;
}

/* k_ESteamAPIInitResult_FailedGeneric: the engine treats this as "Steam unavailable" and runs offline. */
int __cdecl SteamInternal_SteamAPI_Init(const char *checkVersions, char *outErrMsg)
{
    (void)checkVersions;
    if (outErrMsg)
        outErrMsg[0] = '\0';
    return 1;
}

/* ---- libvpx --------------------------------------------------------------------
 * Only used by the theater recorder (src/vpx/vpx.cpp) to write .webm clips. There is no 32-bit
 * libvpx for mingw here, so every entry point reports incapability; recording is disabled, nothing
 * else in the engine touches it.
 */
/* vpx_codec_iface_t is an opaque struct in libvpx's public headers; we need a definition for the
 * instance the engine takes the address of. */
struct vpx_codec_iface
{
    int unused;
};
vpx_codec_iface_t vpx_codec_vp8_cx_algo;

vpx_codec_iface_t *vpx_codec_vp8_cx(void)
{
    return &vpx_codec_vp8_cx_algo;
}

vpx_codec_err_t vpx_codec_enc_config_default(vpx_codec_iface_t *iface,
                                             vpx_codec_enc_cfg_t *cfg, unsigned int usage)
{
    (void)iface; (void)cfg; (void)usage;
    return VPX_CODEC_INCAPABLE;
}

vpx_codec_err_t vpx_codec_enc_init_ver(vpx_codec_ctx_t *ctx, vpx_codec_iface_t *iface,
                                       const vpx_codec_enc_cfg_t *cfg, vpx_codec_flags_t flags, int ver)
{
    (void)ctx; (void)iface; (void)cfg; (void)flags; (void)ver;
    return VPX_CODEC_INCAPABLE;
}

vpx_codec_err_t vpx_codec_enc_config_set(vpx_codec_ctx_t *ctx, const vpx_codec_enc_cfg_t *cfg)
{
    (void)ctx; (void)cfg;
    return VPX_CODEC_INCAPABLE;
}

vpx_codec_err_t vpx_codec_encode(vpx_codec_ctx_t *ctx, const vpx_image_t *img,
                                 vpx_codec_pts_t pts, unsigned long duration,
                                 vpx_enc_frame_flags_t flags, unsigned long deadline)
{
    (void)ctx; (void)img; (void)pts; (void)duration; (void)flags; (void)deadline;
    return VPX_CODEC_INCAPABLE;
}

const vpx_codec_cx_pkt_t *vpx_codec_get_cx_data(vpx_codec_ctx_t *ctx, vpx_codec_iter_t *iter)
{
    (void)ctx; (void)iter;
    return nullptr;
}

vpx_codec_err_t vpx_codec_destroy(vpx_codec_ctx_t *ctx)
{
    (void)ctx;
    return VPX_CODEC_OK;
}

vpx_image_t *vpx_img_alloc(vpx_image_t *img, vpx_img_fmt_t fmt,
                           unsigned int d_w, unsigned int d_h, unsigned int align)
{
    (void)img; (void)fmt; (void)d_w; (void)d_h; (void)align;
    return nullptr;
}

void vpx_img_free(vpx_image_t *img)
{
    (void)img;
}
}

#endif /* !_MSC_VER */
