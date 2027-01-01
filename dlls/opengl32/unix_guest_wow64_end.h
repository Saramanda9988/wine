/* Centralized WoW64 guest-window dispatch wrappers for opengl32.
 * Included right before __wine_unix_call_wow64_funcs[] in unix_thunks.c.
 */
#ifndef UMESHU_OPENGL_WOW64_END_H
#define UMESHU_OPENGL_WOW64_END_H

#undef ULongToPtr
#undef get_teb64
#undef copy_wow64_ptr32s
#define UMESHU_RAW_HANDLE(x) ((void *)(ULONG_PTR)(ULONG)(x))

#define UMESHU_WOW64_UNADAPTED(fn) \
static NTSTATUS umeshu_##fn( void *args ) { return opengl_guest_call_unadapted( (fn), args ); }

#define UMESHU_WOW64_PTR0(fn) \
static NTSTATUS umeshu_##fn( void *args ) { return opengl_guest_call_ptrs( (fn), args, 0, NULL, 0 ); }

#define UMESHU_WOW64_PTRS(fn, req, ...) \
static NTSTATUS umeshu_##fn( void *args ) \
{ \
    static const uint8_t offs[] = { __VA_ARGS__ }; \
    return opengl_guest_call_ptrs( (fn), args, (req), offs, (unsigned int)ARRAY_SIZE(offs) ); \
}

#define UMESHU_WOW64_BINDING(fn, binding, ...) \
static NTSTATUS umeshu_##fn( void *args ) \
{ \
    static const uint8_t offs[] = { __VA_ARGS__ }; \
    return opengl_guest_call_with_binding( (fn), args, (binding), offs, (unsigned int)ARRAY_SIZE(offs) ); \
}

#define UMESHU_WOW64_BUFDATA(fn, size_off, data_off) \
static NTSTATUS umeshu_##fn( void *args ) \
{ \
    return opengl_guest_call_buffer_data( (fn), args, (size_off), (data_off) ); \
}

#define UMESHU_WOW64_PTR_ARRAY(fn, elem_ptrs, chk_ebo, ...) \
static NTSTATUS umeshu_##fn( void *args ) \
{ \
    static const uint8_t offs[] = { __VA_ARGS__ }; \
    return opengl_guest_call_ptr_array( (fn), args, (elem_ptrs), (chk_ebo), offs, (unsigned int)ARRAY_SIZE(offs) ); \
}

/* --- Handwritten WGL / Debug / GetPointerv / Sync / String special wrappers --- */

static NTSTATUS umeshu_wow64_wgl_wglDeleteContext( void *args )
{
    struct { PTR32 teb; PTR32 oldContext; BOOL ret; } *params = args;
    umeshu_guest_layout_v1 layout;
    TEB *teb = NULL;
    void *ctx = NULL;
    NTSTATUS status;

    if ((status = opengl_guest_get_layout( &layout )) != STATUS_SUCCESS) return status;
    if (!opengl_guest_is_window( &layout )) return opengl_guest_call_raw_identity( &layout, wow64_wgl_wglDeleteContext, args );
    if ((status = opengl_guest_get_teb64( &layout, params->teb, &teb )) != STATUS_SUCCESS) return status;
    if ((status = opengl_guest_decode_required( &layout, params->oldContext, sizeof(struct opengl_client_context), &ctx )) != STATUS_SUCCESS) return status;
    params->ret = wrap_wglDeleteContext( teb, (HGLRC)ctx );
    return STATUS_SUCCESS;
}

static NTSTATUS umeshu_wow64_wgl_wglGetPixelFormat( void *args )
{
    struct { PTR32 teb; PTR32 hdc; int ret; } *params = args;
    umeshu_guest_layout_v1 layout;
    const struct opengl_funcs *funcs;
    NTSTATUS status;

    if ((status = opengl_guest_get_layout( &layout )) != STATUS_SUCCESS) return status;
    if (!opengl_guest_is_window( &layout )) return opengl_guest_call_raw_identity( &layout, wow64_wgl_wglGetPixelFormat, args );
    funcs = get_dc_funcs( (HDC)UMESHU_RAW_HANDLE(params->hdc) );
    if (!funcs || !funcs->p_wglGetPixelFormat) return STATUS_NOT_IMPLEMENTED;
    params->ret = funcs->p_wglGetPixelFormat( (HDC)UMESHU_RAW_HANDLE(params->hdc) );
    return STATUS_SUCCESS;
}

static NTSTATUS umeshu_wow64_wgl_wglSetPixelFormat( void *args )
{
    struct { PTR32 teb; PTR32 hdc; int ipfd; PTR32 ppfd; BOOL ret; } *params = args;
    umeshu_guest_layout_v1 layout;
    const struct opengl_funcs *funcs;
    void *ppfd = NULL;
    NTSTATUS status;

    if ((status = opengl_guest_get_layout( &layout )) != STATUS_SUCCESS) return status;
    if (!opengl_guest_is_window( &layout )) return opengl_guest_call_raw_identity( &layout, wow64_wgl_wglSetPixelFormat, args );
    if ((status = opengl_guest_decode_optional( &layout, params->ppfd, sizeof(PIXELFORMATDESCRIPTOR), &ppfd )) != STATUS_SUCCESS) return status;
    funcs = get_dc_funcs( (HDC)UMESHU_RAW_HANDLE(params->hdc) );
    if (!funcs || !funcs->p_wglSetPixelFormat) return STATUS_NOT_IMPLEMENTED;
    params->ret = funcs->p_wglSetPixelFormat( (HDC)UMESHU_RAW_HANDLE(params->hdc), params->ipfd, ppfd );
    return STATUS_SUCCESS;
}

static NTSTATUS umeshu_wow64_wgl_wglSwapBuffers( void *args )
{
    struct { PTR32 teb; PTR32 hdc; BOOL ret; } *params = args;
    umeshu_guest_layout_v1 layout;
    TEB *teb = NULL;
    NTSTATUS status;

    if ((status = opengl_guest_get_layout( &layout )) != STATUS_SUCCESS) return status;
    if (!opengl_guest_is_window( &layout )) return opengl_guest_call_raw_identity( &layout, wow64_wgl_wglSwapBuffers, args );
    if ((status = opengl_guest_get_teb64( &layout, params->teb, &teb )) != STATUS_SUCCESS) return status;
    params->ret = wrap_wglSwapBuffers( teb, (HDC)UMESHU_RAW_HANDLE(params->hdc) );
    return STATUS_SUCCESS;
}

static NTSTATUS umeshu_wow64_ext_wglSetPixelFormatWINE( void *args )
{
    struct { PTR32 teb; PTR32 hdc; int format; BOOL ret; } *params = args;
    umeshu_guest_layout_v1 layout;
    const struct opengl_funcs *funcs;
    NTSTATUS status;

    if ((status = opengl_guest_get_layout( &layout )) != STATUS_SUCCESS) return status;
    if (!opengl_guest_is_window( &layout )) return opengl_guest_call_raw_identity( &layout, wow64_ext_wglSetPixelFormatWINE, args );
    funcs = get_dc_funcs( (HDC)UMESHU_RAW_HANDLE(params->hdc) );
    if (!funcs || !funcs->p_wglSetPixelFormatWINE) return STATUS_NOT_IMPLEMENTED;
    params->ret = funcs->p_wglSetPixelFormatWINE( (HDC)UMESHU_RAW_HANDLE(params->hdc), params->format );
    return STATUS_SUCCESS;
}

static NTSTATUS umeshu_wow64_ext_wglCreateContextAttribsARB( void *args )
{
    struct { PTR32 teb; PTR32 hDC; PTR32 hShareContext; PTR32 attribList; PTR32 ret; } *params = args;
    umeshu_guest_layout_v1 layout;
    TEB *teb = NULL;
    void *share = NULL, *attribs = NULL, *client_ctx = NULL;
    HGLRC ret_ctx;
    NTSTATUS status;

    if ((status = opengl_guest_get_layout( &layout )) != STATUS_SUCCESS) return status;
    if (!opengl_guest_is_window( &layout )) return opengl_guest_call_raw_identity( &layout, wow64_ext_wglCreateContextAttribsARB, args );
    if ((status = opengl_guest_get_teb64( &layout, params->teb, &teb )) != STATUS_SUCCESS) return status;
    if ((status = opengl_guest_decode_optional( &layout, params->hShareContext, sizeof(struct opengl_client_context), &share )) != STATUS_SUCCESS) return status;
    if ((status = opengl_guest_decode_optional( &layout, params->attribList, sizeof(int), &attribs )) != STATUS_SUCCESS) return status;
    if ((status = opengl_guest_decode_required( &layout, params->ret, sizeof(struct opengl_client_context), &client_ctx )) != STATUS_SUCCESS) return status;
    ret_ctx = wrap_wglCreateContextAttribsARB( teb, (HDC)UMESHU_RAW_HANDLE(params->hDC), (HGLRC)share, attribs, (HGLRC)client_ctx );
    return opengl_guest_encode_span( &layout, ret_ctx, sizeof(struct opengl_client_context), &params->ret );
}

static NTSTATUS umeshu_wow64_ext_wglCreatePbufferARB( void *args )
{
    struct { PTR32 teb; PTR32 hDC; int iPixelFormat; int iWidth; int iHeight; PTR32 piAttribList; PTR32 ret; } *params = args;
    umeshu_guest_layout_v1 layout;
    TEB *teb = NULL;
    void *attribs = NULL, *client_pb = NULL;
    HPBUFFERARB ret_pb;
    NTSTATUS status;

    if ((status = opengl_guest_get_layout( &layout )) != STATUS_SUCCESS) return status;
    if (!opengl_guest_is_window( &layout )) return opengl_guest_call_raw_identity( &layout, wow64_ext_wglCreatePbufferARB, args );
    if ((status = opengl_guest_get_teb64( &layout, params->teb, &teb )) != STATUS_SUCCESS) return status;
    if ((status = opengl_guest_decode_optional( &layout, params->piAttribList, sizeof(int), &attribs )) != STATUS_SUCCESS) return status;
    if ((status = opengl_guest_decode_required( &layout, params->ret, sizeof(struct opengl_client_pbuffer), &client_pb )) != STATUS_SUCCESS) return status;
    ret_pb = wrap_wglCreatePbufferARB( teb, (HDC)UMESHU_RAW_HANDLE(params->hDC), params->iPixelFormat, params->iWidth, params->iHeight, attribs, (HPBUFFERARB)client_pb );
    return opengl_guest_encode_span( &layout, ret_pb, sizeof(struct opengl_client_pbuffer), &params->ret );
}

static NTSTATUS umeshu_wow64_ext_wglMakeContextCurrentARB( void *args )
{
    struct { PTR32 teb; PTR32 hDrawDC; PTR32 hReadDC; PTR32 hglrc; BOOL ret; } *params = args;
    umeshu_guest_layout_v1 layout;
    TEB *teb = NULL;
    void *ctx = NULL;
    NTSTATUS status;

    if ((status = opengl_guest_get_layout( &layout )) != STATUS_SUCCESS) return status;
    if (!opengl_guest_is_window( &layout )) return opengl_guest_call_raw_identity( &layout, wow64_ext_wglMakeContextCurrentARB, args );
    if ((status = opengl_guest_get_teb64( &layout, params->teb, &teb )) != STATUS_SUCCESS) return status;
    if ((status = opengl_guest_decode_optional( &layout, params->hglrc, sizeof(struct opengl_client_context), &ctx )) != STATUS_SUCCESS) return status;
    params->ret = wrap_wglMakeContextCurrentARB( teb, (HDC)UMESHU_RAW_HANDLE(params->hDrawDC), (HDC)UMESHU_RAW_HANDLE(params->hReadDC), (HGLRC)ctx );
    return STATUS_SUCCESS;
}

static NTSTATUS umeshu_wow64_ext_wglBindTexImageARB( void *args )
{
    struct { PTR32 teb; PTR32 hPbuffer; int iBuffer; BOOL ret; } *params = args;
    umeshu_guest_layout_v1 layout;
    const struct opengl_funcs *funcs;
    void *pb = NULL;
    NTSTATUS status;

    if ((status = opengl_guest_get_layout( &layout )) != STATUS_SUCCESS) return status;
    if (!opengl_guest_is_window( &layout )) return opengl_guest_call_raw_identity( &layout, wow64_ext_wglBindTexImageARB, args );
    if ((status = opengl_guest_decode_required( &layout, params->hPbuffer, sizeof(struct opengl_client_pbuffer), &pb )) != STATUS_SUCCESS) return status;
    funcs = get_pbuffer_funcs( (HPBUFFERARB)pb );
    if (!funcs || !funcs->p_wglBindTexImageARB) return STATUS_NOT_IMPLEMENTED;
    params->ret = funcs->p_wglBindTexImageARB( (HPBUFFERARB)pb, params->iBuffer );
    return STATUS_SUCCESS;
}

static NTSTATUS umeshu_wow64_ext_wglDestroyPbufferARB( void *args )
{
    struct { PTR32 teb; PTR32 hPbuffer; BOOL ret; } *params = args;
    umeshu_guest_layout_v1 layout;
    const struct opengl_funcs *funcs;
    void *pb = NULL;
    NTSTATUS status;

    if ((status = opengl_guest_get_layout( &layout )) != STATUS_SUCCESS) return status;
    if (!opengl_guest_is_window( &layout )) return opengl_guest_call_raw_identity( &layout, wow64_ext_wglDestroyPbufferARB, args );
    if ((status = opengl_guest_decode_required( &layout, params->hPbuffer, sizeof(struct opengl_client_pbuffer), &pb )) != STATUS_SUCCESS) return status;
    funcs = get_pbuffer_funcs( (HPBUFFERARB)pb );
    if (!funcs || !funcs->p_wglDestroyPbufferARB) return STATUS_NOT_IMPLEMENTED;
    params->ret = funcs->p_wglDestroyPbufferARB( (HPBUFFERARB)pb );
    return STATUS_SUCCESS;
}

static NTSTATUS umeshu_wow64_ext_wglGetPbufferDCARB( void *args )
{
    struct { PTR32 teb; PTR32 hPbuffer; PTR32 ret; } *params = args;
    umeshu_guest_layout_v1 layout;
    const struct opengl_funcs *funcs;
    void *pb = NULL;
    NTSTATUS status;

    if ((status = opengl_guest_get_layout( &layout )) != STATUS_SUCCESS) return status;
    if (!opengl_guest_is_window( &layout )) return opengl_guest_call_raw_identity( &layout, wow64_ext_wglGetPbufferDCARB, args );
    if ((status = opengl_guest_decode_required( &layout, params->hPbuffer, sizeof(struct opengl_client_pbuffer), &pb )) != STATUS_SUCCESS) return status;
    funcs = get_pbuffer_funcs( (HPBUFFERARB)pb );
    if (!funcs || !funcs->p_wglGetPbufferDCARB) return STATUS_NOT_IMPLEMENTED;
    params->ret = (PTR32)(UINT_PTR)funcs->p_wglGetPbufferDCARB( (HPBUFFERARB)pb );
    return STATUS_SUCCESS;
}

static NTSTATUS umeshu_wow64_ext_wglQueryPbufferARB( void *args )
{
    struct { PTR32 teb; PTR32 hPbuffer; int iAttribute; PTR32 piValue; BOOL ret; } *params = args;
    umeshu_guest_layout_v1 layout;
    const struct opengl_funcs *funcs;
    void *pb = NULL, *val = NULL;
    NTSTATUS status;

    if ((status = opengl_guest_get_layout( &layout )) != STATUS_SUCCESS) return status;
    if (!opengl_guest_is_window( &layout )) return opengl_guest_call_raw_identity( &layout, wow64_ext_wglQueryPbufferARB, args );
    if ((status = opengl_guest_decode_required( &layout, params->hPbuffer, sizeof(struct opengl_client_pbuffer), &pb )) != STATUS_SUCCESS) return status;
    if ((status = opengl_guest_decode_optional( &layout, params->piValue, sizeof(int), &val )) != STATUS_SUCCESS) return status;
    funcs = get_pbuffer_funcs( (HPBUFFERARB)pb );
    if (!funcs || !funcs->p_wglQueryPbufferARB) return STATUS_NOT_IMPLEMENTED;
    params->ret = funcs->p_wglQueryPbufferARB( (HPBUFFERARB)pb, params->iAttribute, val );
    return STATUS_SUCCESS;
}

static NTSTATUS umeshu_wow64_ext_wglReleasePbufferDCARB( void *args )
{
    struct { PTR32 teb; PTR32 hPbuffer; PTR32 hDC; int ret; } *params = args;
    umeshu_guest_layout_v1 layout;
    const struct opengl_funcs *funcs;
    void *pb = NULL;
    NTSTATUS status;

    if ((status = opengl_guest_get_layout( &layout )) != STATUS_SUCCESS) return status;
    if (!opengl_guest_is_window( &layout )) return opengl_guest_call_raw_identity( &layout, wow64_ext_wglReleasePbufferDCARB, args );
    if ((status = opengl_guest_decode_required( &layout, params->hPbuffer, sizeof(struct opengl_client_pbuffer), &pb )) != STATUS_SUCCESS) return status;
    funcs = get_pbuffer_funcs( (HPBUFFERARB)pb );
    if (!funcs || !funcs->p_wglReleasePbufferDCARB) return STATUS_NOT_IMPLEMENTED;
    params->ret = funcs->p_wglReleasePbufferDCARB( (HPBUFFERARB)pb, (HDC)UMESHU_RAW_HANDLE(params->hDC) );
    return STATUS_SUCCESS;
}

static NTSTATUS umeshu_wow64_ext_wglReleaseTexImageARB( void *args )
{
    struct { PTR32 teb; PTR32 hPbuffer; int iBuffer; BOOL ret; } *params = args;
    umeshu_guest_layout_v1 layout;
    const struct opengl_funcs *funcs;
    void *pb = NULL;
    NTSTATUS status;

    if ((status = opengl_guest_get_layout( &layout )) != STATUS_SUCCESS) return status;
    if (!opengl_guest_is_window( &layout )) return opengl_guest_call_raw_identity( &layout, wow64_ext_wglReleaseTexImageARB, args );
    if ((status = opengl_guest_decode_required( &layout, params->hPbuffer, sizeof(struct opengl_client_pbuffer), &pb )) != STATUS_SUCCESS) return status;
    funcs = get_pbuffer_funcs( (HPBUFFERARB)pb );
    if (!funcs || !funcs->p_wglReleaseTexImageARB) return STATUS_NOT_IMPLEMENTED;
    params->ret = funcs->p_wglReleaseTexImageARB( (HPBUFFERARB)pb, params->iBuffer );
    return STATUS_SUCCESS;
}

static NTSTATUS umeshu_wow64_ext_wglSetPbufferAttribARB( void *args )
{
    struct { PTR32 teb; PTR32 hPbuffer; PTR32 piAttribList; BOOL ret; } *params = args;
    umeshu_guest_layout_v1 layout;
    const struct opengl_funcs *funcs;
    void *pb = NULL, *attribs = NULL;
    NTSTATUS status;

    if ((status = opengl_guest_get_layout( &layout )) != STATUS_SUCCESS) return status;
    if (!opengl_guest_is_window( &layout )) return opengl_guest_call_raw_identity( &layout, wow64_ext_wglSetPbufferAttribARB, args );
    if ((status = opengl_guest_decode_required( &layout, params->hPbuffer, sizeof(struct opengl_client_pbuffer), &pb )) != STATUS_SUCCESS) return status;
    if ((status = opengl_guest_decode_optional( &layout, params->piAttribList, sizeof(int), &attribs )) != STATUS_SUCCESS) return status;
    funcs = get_pbuffer_funcs( (HPBUFFERARB)pb );
    if (!funcs || !funcs->p_wglSetPbufferAttribARB) return STATUS_NOT_IMPLEMENTED;
    params->ret = funcs->p_wglSetPbufferAttribARB( (HPBUFFERARB)pb, attribs );
    return STATUS_SUCCESS;
}

static NTSTATUS umeshu_wow64_ext_wglQueryRendererIntegerWINE( void *args )
{
    struct { PTR32 teb; PTR32 dc; GLint renderer; GLenum attribute; PTR32 value; BOOL ret; } *params = args;
    umeshu_guest_layout_v1 layout;
    const struct opengl_funcs *funcs;
    void *val = NULL;
    NTSTATUS status;

    if ((status = opengl_guest_get_layout( &layout )) != STATUS_SUCCESS) return status;
    if (!opengl_guest_is_window( &layout )) return opengl_guest_call_raw_identity( &layout, wow64_ext_wglQueryRendererIntegerWINE, args );
    if ((status = opengl_guest_decode_optional( &layout, params->value, sizeof(GLuint), &val )) != STATUS_SUCCESS) return status;
    funcs = get_dc_funcs( (HDC)UMESHU_RAW_HANDLE(params->dc) );
    if (!funcs || !funcs->p_wglQueryRendererIntegerWINE) return STATUS_NOT_IMPLEMENTED;
    params->ret = funcs->p_wglQueryRendererIntegerWINE( (HDC)UMESHU_RAW_HANDLE(params->dc), params->renderer, params->attribute, val );
    return STATUS_SUCCESS;
}

static NTSTATUS umeshu_wow64_ext_wglQueryRendererStringWINE( void *args )
{
    struct { PTR32 teb; PTR32 dc; GLint renderer; GLenum attribute; PTR32 ret; } *params = args;
    umeshu_guest_layout_v1 layout;
    const struct opengl_funcs *funcs;
    const GLchar *ret;
    NTSTATUS status;

    if ((status = opengl_guest_get_layout( &layout )) != STATUS_SUCCESS) return status;
    if (!opengl_guest_is_window( &layout )) return opengl_guest_call_raw_identity( &layout, wow64_ext_wglQueryRendererStringWINE, args );
    funcs = get_dc_funcs( (HDC)UMESHU_RAW_HANDLE(params->dc) );
    if (!funcs || !funcs->p_wglQueryRendererStringWINE) return STATUS_NOT_IMPLEMENTED;
    ret = funcs->p_wglQueryRendererStringWINE( (HDC)UMESHU_RAW_HANDLE(params->dc), params->renderer, params->attribute );
    return return_wow64_string( ret, &params->ret );
}

static NTSTATUS umeshu_wow64_ext_wglQueryCurrentRendererStringWINE( void *args )
{
    return opengl_guest_call_ptrs( wow64_ext_wglQueryCurrentRendererStringWINE, args, 0, NULL, 0 );
}

static NTSTATUS umeshu_wow64_gl_glGetString( void *args )
{
    return opengl_guest_call_ptrs( wow64_gl_glGetString, args, 0, NULL, 0 );
}

static NTSTATUS umeshu_wow64_ext_glGetStringi( void *args )
{
    return opengl_guest_call_ptrs( wow64_ext_glGetStringi, args, 0, NULL, 0 );
}

static NTSTATUS umeshu_wow64_ext_glDebugMessageCallback( void *args )
{
    struct { PTR32 teb; PTR32 callback; PTR32 userParam; } *params = args;
    umeshu_guest_layout_v1 layout;
    TEB *teb = NULL;
    const struct opengl_funcs *funcs;
    NTSTATUS status;

    if ((status = opengl_guest_get_layout( &layout )) != STATUS_SUCCESS) return status;
    if (!opengl_guest_is_window( &layout )) return opengl_guest_call_raw_identity( &layout, wow64_ext_glDebugMessageCallback, args );
    if ((status = opengl_guest_get_teb64( &layout, params->teb, &teb )) != STATUS_SUCCESS) return status;
    funcs = teb->glTable;
    if (!funcs->p_glDebugMessageCallback) return STATUS_NOT_IMPLEMENTED;
    /* Keep callback and userParam as raw guest32 values for KeUserDispatchCallback. */
    wrap_glDebugMessageCallback( teb, (GLDEBUGPROC)UMESHU_RAW_HANDLE(params->callback), UMESHU_RAW_HANDLE(params->userParam), funcs->p_glDebugMessageCallback );
    return STATUS_SUCCESS;
}

static NTSTATUS umeshu_wow64_ext_glDebugMessageCallbackARB( void *args )
{
    struct { PTR32 teb; PTR32 callback; PTR32 userParam; } *params = args;
    umeshu_guest_layout_v1 layout;
    TEB *teb = NULL;
    const struct opengl_funcs *funcs;
    NTSTATUS status;

    if ((status = opengl_guest_get_layout( &layout )) != STATUS_SUCCESS) return status;
    if (!opengl_guest_is_window( &layout )) return opengl_guest_call_raw_identity( &layout, wow64_ext_glDebugMessageCallbackARB, args );
    if ((status = opengl_guest_get_teb64( &layout, params->teb, &teb )) != STATUS_SUCCESS) return status;
    funcs = teb->glTable;
    if (!funcs->p_glDebugMessageCallbackARB) return STATUS_NOT_IMPLEMENTED;
    wrap_glDebugMessageCallback( teb, (GLDEBUGPROC)UMESHU_RAW_HANDLE(params->callback), UMESHU_RAW_HANDLE(params->userParam), funcs->p_glDebugMessageCallbackARB );
    return STATUS_SUCCESS;
}

static NTSTATUS umeshu_wow64_ext_glDebugMessageCallbackAMD( void *args )
{
    struct { PTR32 teb; PTR32 callback; PTR32 userParam; } *params = args;
    umeshu_guest_layout_v1 layout;
    TEB *teb = NULL;
    const struct opengl_funcs *funcs;
    NTSTATUS status;

    if ((status = opengl_guest_get_layout( &layout )) != STATUS_SUCCESS) return status;
    if (!opengl_guest_is_window( &layout )) return opengl_guest_call_raw_identity( &layout, wow64_ext_glDebugMessageCallbackAMD, args );
    if ((status = opengl_guest_get_teb64( &layout, params->teb, &teb )) != STATUS_SUCCESS) return status;
    funcs = teb->glTable;
    if (!funcs->p_glDebugMessageCallbackAMD) return STATUS_NOT_IMPLEMENTED;
    wrap_glDebugMessageCallbackAMD( teb, (GLDEBUGPROCAMD)UMESHU_RAW_HANDLE(params->callback), UMESHU_RAW_HANDLE(params->userParam), funcs->p_glDebugMessageCallbackAMD );
    return STATUS_SUCCESS;
}

static NTSTATUS umeshu_wow64_gl_glGetPointerv( void *args )
{
    struct { PTR32 teb; GLenum pname; PTR32 params; } *params = args;
    umeshu_guest_layout_v1 layout;
    TEB *teb = NULL;
    const struct opengl_funcs *funcs;
    void *out_slot = NULL, *ptr_val = NULL;
    NTSTATUS status;

    if ((status = opengl_guest_get_layout( &layout )) != STATUS_SUCCESS) return status;
    if (!opengl_guest_is_window( &layout )) return opengl_guest_call_raw_identity( &layout, wow64_gl_glGetPointerv, args );
    if ((status = opengl_guest_get_teb64( &layout, params->teb, &teb )) != STATUS_SUCCESS) return status;
    if ((status = opengl_guest_decode_required( &layout, params->params, sizeof(PTR32), &out_slot )) != STATUS_SUCCESS) return status;
    funcs = teb->glTable;
    if (!funcs->p_glGetPointerv) return STATUS_NOT_IMPLEMENTED;
    funcs->p_glGetPointerv( params->pname, &ptr_val );
    return opengl_guest_encode_gl_pointer( &layout, teb, params->pname, -1, ptr_val, (PTR32 *)out_slot );
}

static NTSTATUS umeshu_wow64_ext_glGetPointervEXT( void *args )
{
    struct { PTR32 teb; GLenum pname; PTR32 params; } *params = args;
    umeshu_guest_layout_v1 layout;
    TEB *teb = NULL;
    const struct opengl_funcs *funcs;
    void *out_slot = NULL, *ptr_val = NULL;
    NTSTATUS status;

    if ((status = opengl_guest_get_layout( &layout )) != STATUS_SUCCESS) return status;
    if (!opengl_guest_is_window( &layout )) return opengl_guest_call_raw_identity( &layout, wow64_ext_glGetPointervEXT, args );
    if ((status = opengl_guest_get_teb64( &layout, params->teb, &teb )) != STATUS_SUCCESS) return status;
    if ((status = opengl_guest_decode_required( &layout, params->params, sizeof(PTR32), &out_slot )) != STATUS_SUCCESS) return status;
    funcs = teb->glTable;
    if (!funcs->p_glGetPointervEXT) return STATUS_NOT_IMPLEMENTED;
    funcs->p_glGetPointervEXT( params->pname, &ptr_val );
    return opengl_guest_encode_gl_pointer( &layout, teb, params->pname, -1, ptr_val, (PTR32 *)out_slot );
}

static NTSTATUS umeshu_wow64_ext_glGetVertexAttribPointerv( void *args )
{
    struct { PTR32 teb; GLuint index; GLenum pname; PTR32 pointer; } *params = args;
    umeshu_guest_layout_v1 layout;
    TEB *teb = NULL;
    const struct opengl_funcs *funcs;
    void *out_slot = NULL, *ptr_val = NULL;
    NTSTATUS status;

    if ((status = opengl_guest_get_layout( &layout )) != STATUS_SUCCESS) return status;
    if (!opengl_guest_is_window( &layout )) return opengl_guest_call_raw_identity( &layout, wow64_ext_glGetVertexAttribPointerv, args );
    if ((status = opengl_guest_get_teb64( &layout, params->teb, &teb )) != STATUS_SUCCESS) return status;
    if ((status = opengl_guest_decode_required( &layout, params->pointer, sizeof(PTR32), &out_slot )) != STATUS_SUCCESS) return status;
    funcs = teb->glTable;
    if (!funcs->p_glGetVertexAttribPointerv) return STATUS_NOT_IMPLEMENTED;
    funcs->p_glGetVertexAttribPointerv( params->index, params->pname, &ptr_val );
    return opengl_guest_encode_gl_pointer( &layout, teb, params->pname, (GLint)params->index, ptr_val, (PTR32 *)out_slot );
}

static NTSTATUS umeshu_wow64_ext_glGetVertexAttribPointervARB( void *args )
{
    struct { PTR32 teb; GLuint index; GLenum pname; PTR32 pointer; } *params = args;
    umeshu_guest_layout_v1 layout;
    TEB *teb = NULL;
    const struct opengl_funcs *funcs;
    void *out_slot = NULL, *ptr_val = NULL;
    NTSTATUS status;

    if ((status = opengl_guest_get_layout( &layout )) != STATUS_SUCCESS) return status;
    if (!opengl_guest_is_window( &layout )) return opengl_guest_call_raw_identity( &layout, wow64_ext_glGetVertexAttribPointervARB, args );
    if ((status = opengl_guest_get_teb64( &layout, params->teb, &teb )) != STATUS_SUCCESS) return status;
    if ((status = opengl_guest_decode_required( &layout, params->pointer, sizeof(PTR32), &out_slot )) != STATUS_SUCCESS) return status;
    funcs = teb->glTable;
    if (!funcs->p_glGetVertexAttribPointervARB) return STATUS_NOT_IMPLEMENTED;
    funcs->p_glGetVertexAttribPointervARB( params->index, params->pname, &ptr_val );
    return opengl_guest_encode_gl_pointer( &layout, teb, params->pname, (GLint)params->index, ptr_val, (PTR32 *)out_slot );
}

static NTSTATUS umeshu_wow64_ext_glFenceSync( void *args )
{
    struct { PTR32 teb; GLenum condition; GLbitfield flags; PTR32 ret; } *params = args;
    umeshu_guest_layout_v1 layout;
    TEB *teb = NULL;
    const struct opengl_funcs *funcs;
    void *client_sync = NULL;
    GLsync ret_sync;
    NTSTATUS status;

    if ((status = opengl_guest_get_layout( &layout )) != STATUS_SUCCESS) return status;
    if (!opengl_guest_is_window( &layout )) return opengl_guest_call_raw_identity( &layout, wow64_ext_glFenceSync, args );
    if ((status = opengl_guest_get_teb64( &layout, params->teb, &teb )) != STATUS_SUCCESS) return status;
    if ((status = opengl_guest_decode_required( &layout, params->ret, sizeof(struct __GLsync), &client_sync )) != STATUS_SUCCESS) return status;
    funcs = teb->glTable;
    if (!funcs->p_glFenceSync) return STATUS_NOT_IMPLEMENTED;
    ret_sync = wrap_glFenceSync( teb, params->condition, params->flags, (GLsync)client_sync, funcs->p_glFenceSync );
    return opengl_guest_encode_span( &layout, ret_sync, sizeof(struct __GLsync), &params->ret );
}

UMESHU_WOW64_PTRS(wow64_gl_glAreTexturesResident, 0u, 12, 8)
UMESHU_WOW64_BINDING(wow64_gl_glBitmap, GL_PIXEL_UNPACK_BUFFER_BINDING, 28)
UMESHU_WOW64_PTRS(wow64_gl_glCallLists, 0u, 12)
UMESHU_WOW64_PTRS(wow64_gl_glClipPlane, 0u, 8)
UMESHU_WOW64_PTRS(wow64_gl_glColor3bv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glColor3dv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glColor3fv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glColor3iv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glColor3sv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glColor3ubv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glColor3uiv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glColor3usv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glColor4bv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glColor4dv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glColor4fv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glColor4iv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glColor4sv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glColor4ubv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glColor4uiv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glColor4usv, 0u, 4)
UMESHU_WOW64_BINDING(wow64_gl_glColorPointer, GL_ARRAY_BUFFER_BINDING, 16)
UMESHU_WOW64_PTRS(wow64_gl_glDeleteTextures, 0u, 8)
UMESHU_WOW64_BINDING(wow64_gl_glDrawElements, GL_ELEMENT_ARRAY_BUFFER_BINDING, 16)
UMESHU_WOW64_BINDING(wow64_gl_glDrawPixels, GL_PIXEL_UNPACK_BUFFER_BINDING, 20)
UMESHU_WOW64_BINDING(wow64_gl_glEdgeFlagPointer, GL_ARRAY_BUFFER_BINDING, 8)
UMESHU_WOW64_PTRS(wow64_gl_glEdgeFlagv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glEvalCoord1dv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glEvalCoord1fv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glEvalCoord2dv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glEvalCoord2fv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glFeedbackBuffer, 0u, 12)
UMESHU_WOW64_PTRS(wow64_gl_glFogfv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_gl_glFogiv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_gl_glGenTextures, 0u, 8)
UMESHU_WOW64_PTRS(wow64_gl_glGetBooleanv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_gl_glGetClipPlane, 0u, 8)
UMESHU_WOW64_PTRS(wow64_gl_glGetDoublev, 0u, 8)
UMESHU_WOW64_PTRS(wow64_gl_glGetFloatv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_gl_glGetIntegerv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_gl_glGetLightfv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_gl_glGetLightiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_gl_glGetMapdv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_gl_glGetMapfv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_gl_glGetMapiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_gl_glGetMaterialfv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_gl_glGetMaterialiv, 0u, 12)
UMESHU_WOW64_BINDING(wow64_gl_glGetPixelMapfv, GL_PIXEL_PACK_BUFFER_BINDING, 8)
UMESHU_WOW64_BINDING(wow64_gl_glGetPixelMapuiv, GL_PIXEL_PACK_BUFFER_BINDING, 8)
UMESHU_WOW64_BINDING(wow64_gl_glGetPixelMapusv, GL_PIXEL_PACK_BUFFER_BINDING, 8)
UMESHU_WOW64_BINDING(wow64_gl_glGetPolygonStipple, GL_PIXEL_PACK_BUFFER_BINDING, 4)
UMESHU_WOW64_PTRS(wow64_gl_glGetTexEnvfv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_gl_glGetTexEnviv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_gl_glGetTexGendv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_gl_glGetTexGenfv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_gl_glGetTexGeniv, 0u, 12)
UMESHU_WOW64_BINDING(wow64_gl_glGetTexImage, GL_PIXEL_PACK_BUFFER_BINDING, 20)
UMESHU_WOW64_PTRS(wow64_gl_glGetTexLevelParameterfv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_gl_glGetTexLevelParameteriv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_gl_glGetTexParameterfv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_gl_glGetTexParameteriv, 0u, 12)
UMESHU_WOW64_BINDING(wow64_gl_glIndexPointer, GL_ARRAY_BUFFER_BINDING, 12)
UMESHU_WOW64_PTRS(wow64_gl_glIndexdv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glIndexfv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glIndexiv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glIndexsv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glIndexubv, 0u, 4)
UMESHU_WOW64_BINDING(wow64_gl_glInterleavedArrays, GL_ARRAY_BUFFER_BINDING, 12)
UMESHU_WOW64_PTRS(wow64_gl_glLightModelfv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_gl_glLightModeliv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_gl_glLightfv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_gl_glLightiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_gl_glLoadMatrixd, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glLoadMatrixf, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glMap1d, 0u, 32)
UMESHU_WOW64_PTRS(wow64_gl_glMap1f, 0u, 24)
UMESHU_WOW64_PTRS(wow64_gl_glMap2d, 0u, 56)
UMESHU_WOW64_PTRS(wow64_gl_glMap2f, 0u, 40)
UMESHU_WOW64_PTRS(wow64_gl_glMaterialfv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_gl_glMaterialiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_gl_glMultMatrixd, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glMultMatrixf, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glNormal3bv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glNormal3dv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glNormal3fv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glNormal3iv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glNormal3sv, 0u, 4)
UMESHU_WOW64_BINDING(wow64_gl_glNormalPointer, GL_ARRAY_BUFFER_BINDING, 12)
UMESHU_WOW64_BINDING(wow64_gl_glPixelMapfv, GL_PIXEL_UNPACK_BUFFER_BINDING, 12)
UMESHU_WOW64_BINDING(wow64_gl_glPixelMapuiv, GL_PIXEL_UNPACK_BUFFER_BINDING, 12)
UMESHU_WOW64_BINDING(wow64_gl_glPixelMapusv, GL_PIXEL_UNPACK_BUFFER_BINDING, 12)
UMESHU_WOW64_BINDING(wow64_gl_glPolygonStipple, GL_PIXEL_UNPACK_BUFFER_BINDING, 4)
UMESHU_WOW64_PTRS(wow64_gl_glPrioritizeTextures, 0u, 12, 8)
UMESHU_WOW64_PTRS(wow64_gl_glRasterPos2dv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glRasterPos2fv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glRasterPos2iv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glRasterPos2sv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glRasterPos3dv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glRasterPos3fv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glRasterPos3iv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glRasterPos3sv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glRasterPos4dv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glRasterPos4fv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glRasterPos4iv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glRasterPos4sv, 0u, 4)
UMESHU_WOW64_BINDING(wow64_gl_glReadPixels, GL_PIXEL_PACK_BUFFER_BINDING, 28)
UMESHU_WOW64_PTRS(wow64_gl_glRectdv, 0u, 4, 8)
UMESHU_WOW64_PTRS(wow64_gl_glRectfv, 0u, 4, 8)
UMESHU_WOW64_PTRS(wow64_gl_glRectiv, 0u, 4, 8)
UMESHU_WOW64_PTRS(wow64_gl_glRectsv, 0u, 4, 8)
UMESHU_WOW64_PTRS(wow64_gl_glSelectBuffer, 0u, 8)
UMESHU_WOW64_PTRS(wow64_gl_glTexCoord1dv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glTexCoord1fv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glTexCoord1iv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glTexCoord1sv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glTexCoord2dv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glTexCoord2fv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glTexCoord2iv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glTexCoord2sv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glTexCoord3dv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glTexCoord3fv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glTexCoord3iv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glTexCoord3sv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glTexCoord4dv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glTexCoord4fv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glTexCoord4iv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glTexCoord4sv, 0u, 4)
UMESHU_WOW64_BINDING(wow64_gl_glTexCoordPointer, GL_ARRAY_BUFFER_BINDING, 16)
UMESHU_WOW64_PTRS(wow64_gl_glTexEnvfv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_gl_glTexEnviv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_gl_glTexGendv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_gl_glTexGenfv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_gl_glTexGeniv, 0u, 12)
UMESHU_WOW64_BINDING(wow64_gl_glTexImage1D, GL_PIXEL_UNPACK_BUFFER_BINDING, 32)
UMESHU_WOW64_BINDING(wow64_gl_glTexImage2D, GL_PIXEL_UNPACK_BUFFER_BINDING, 36)
UMESHU_WOW64_PTRS(wow64_gl_glTexParameterfv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_gl_glTexParameteriv, 0u, 12)
UMESHU_WOW64_BINDING(wow64_gl_glTexSubImage1D, GL_PIXEL_UNPACK_BUFFER_BINDING, 28)
UMESHU_WOW64_BINDING(wow64_gl_glTexSubImage2D, GL_PIXEL_UNPACK_BUFFER_BINDING, 36)
UMESHU_WOW64_PTRS(wow64_gl_glVertex2dv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glVertex2fv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glVertex2iv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glVertex2sv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glVertex3dv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glVertex3fv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glVertex3iv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glVertex3sv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glVertex4dv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glVertex4fv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glVertex4iv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_gl_glVertex4sv, 0u, 4)
UMESHU_WOW64_BINDING(wow64_gl_glVertexPointer, GL_ARRAY_BUFFER_BINDING, 16)
UMESHU_WOW64_UNADAPTED(wow64_ext_glActiveVaryingNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glAreProgramsResidentNV)
UMESHU_WOW64_PTRS(wow64_ext_glAreTexturesResidentEXT, 0u, 12, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glAsyncCopyBufferSubDataNVX)
UMESHU_WOW64_UNADAPTED(wow64_ext_glAsyncCopyImageSubDataNVX)
UMESHU_WOW64_PTRS(wow64_ext_glBindAttribLocation, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glBindAttribLocationARB, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glBindBuffersBase, 0u, 16)
UMESHU_WOW64_PTR_ARRAY(wow64_ext_glBindBuffersRange, FALSE, FALSE, 148, 12, 152, 12, 16)
UMESHU_WOW64_PTRS(wow64_ext_glBindFragDataLocation, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glBindFragDataLocationEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glBindFragDataLocationIndexed, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glBindImageTextures, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glBindSamplers, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glBindTextures, 0u, 12)
UMESHU_WOW64_PTR_ARRAY(wow64_ext_glBindVertexBuffers, FALSE, FALSE, 144, 8, 12, 20)
UMESHU_WOW64_PTRS(wow64_ext_glBinormal3bvEXT, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glBinormal3dvEXT, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glBinormal3fvEXT, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glBinormal3ivEXT, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glBinormal3svEXT, 0u, 4)
UMESHU_WOW64_BINDING(wow64_ext_glBinormalPointerEXT, GL_ARRAY_BUFFER_BINDING, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glBitmapxOES)
UMESHU_WOW64_BUFDATA(wow64_ext_glBufferData, 8, 12)
UMESHU_WOW64_BUFDATA(wow64_ext_glBufferDataARB, 8, 12)
UMESHU_WOW64_BUFDATA(wow64_ext_glBufferStorage, 8, 12)
UMESHU_WOW64_BUFDATA(wow64_ext_glBufferSubData, 12, 16)
UMESHU_WOW64_BUFDATA(wow64_ext_glBufferSubDataARB, 12, 16)
UMESHU_WOW64_PTRS(wow64_ext_glClearBufferData, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glClearBufferSubData, 0u, 28)
UMESHU_WOW64_PTRS(wow64_ext_glClearBufferfv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glClearBufferiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glClearBufferuiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glClearNamedBufferData, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glClearNamedBufferDataEXT, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glClearNamedBufferSubData, 0u, 28)
UMESHU_WOW64_PTRS(wow64_ext_glClearNamedBufferSubDataEXT, 0u, 28)
UMESHU_WOW64_PTRS(wow64_ext_glClearNamedFramebufferfv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glClearNamedFramebufferiv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glClearNamedFramebufferuiv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glClearTexImage, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glClearTexSubImage, 0u, 44)
UMESHU_WOW64_UNADAPTED(wow64_ext_glClientWaitSemaphoreui64NVX)
UMESHU_WOW64_PTRS(wow64_ext_glClientWaitSync, 1u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glClipPlanef, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glClipPlanefOES)
UMESHU_WOW64_PTRS(wow64_ext_glClipPlanex, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glClipPlanexOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glColor3fVertex3fvSUN)
UMESHU_WOW64_UNADAPTED(wow64_ext_glColor3hvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glColor3xvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glColor4fNormal3fVertex3fvSUN)
UMESHU_WOW64_UNADAPTED(wow64_ext_glColor4hvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glColor4ubVertex2fvSUN)
UMESHU_WOW64_UNADAPTED(wow64_ext_glColor4ubVertex3fvSUN)
UMESHU_WOW64_UNADAPTED(wow64_ext_glColor4xvOES)
UMESHU_WOW64_PTRS(wow64_ext_glColorP3uiv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glColorP4uiv, 0u, 8)
UMESHU_WOW64_BINDING(wow64_ext_glColorPointerEXT, GL_ARRAY_BUFFER_BINDING, 20)
UMESHU_WOW64_UNADAPTED(wow64_ext_glColorPointerListIBM)
UMESHU_WOW64_UNADAPTED(wow64_ext_glColorPointervINTEL)
UMESHU_WOW64_BINDING(wow64_ext_glColorSubTable, GL_PIXEL_UNPACK_BUFFER_BINDING, 24)
UMESHU_WOW64_BINDING(wow64_ext_glColorSubTableEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 24)
UMESHU_WOW64_BINDING(wow64_ext_glColorTable, GL_PIXEL_UNPACK_BUFFER_BINDING, 24)
UMESHU_WOW64_BINDING(wow64_ext_glColorTableEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 24)
UMESHU_WOW64_PTRS(wow64_ext_glColorTableParameterfv, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glColorTableParameterfvSGI)
UMESHU_WOW64_PTRS(wow64_ext_glColorTableParameteriv, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glColorTableParameterivSGI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glColorTableSGI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glCombinerParameterfvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glCombinerParameterivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glCombinerStageParameterfvNV)
UMESHU_WOW64_PTR_ARRAY(wow64_ext_glCompileShaderIncludeARB, TRUE, FALSE, 140, 8, 16)
UMESHU_WOW64_BINDING(wow64_ext_glCompressedMultiTexImage1DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 32)
UMESHU_WOW64_BINDING(wow64_ext_glCompressedMultiTexImage2DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 36)
UMESHU_WOW64_BINDING(wow64_ext_glCompressedMultiTexImage3DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 40)
UMESHU_WOW64_BINDING(wow64_ext_glCompressedMultiTexSubImage1DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 32)
UMESHU_WOW64_BINDING(wow64_ext_glCompressedMultiTexSubImage2DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 40)
UMESHU_WOW64_BINDING(wow64_ext_glCompressedMultiTexSubImage3DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 48)
UMESHU_WOW64_BINDING(wow64_ext_glCompressedTexImage1D, GL_PIXEL_UNPACK_BUFFER_BINDING, 28)
UMESHU_WOW64_BINDING(wow64_ext_glCompressedTexImage1DARB, GL_PIXEL_UNPACK_BUFFER_BINDING, 28)
UMESHU_WOW64_BINDING(wow64_ext_glCompressedTexImage2D, GL_PIXEL_UNPACK_BUFFER_BINDING, 32)
UMESHU_WOW64_BINDING(wow64_ext_glCompressedTexImage2DARB, GL_PIXEL_UNPACK_BUFFER_BINDING, 32)
UMESHU_WOW64_BINDING(wow64_ext_glCompressedTexImage3D, GL_PIXEL_UNPACK_BUFFER_BINDING, 36)
UMESHU_WOW64_BINDING(wow64_ext_glCompressedTexImage3DARB, GL_PIXEL_UNPACK_BUFFER_BINDING, 36)
UMESHU_WOW64_BINDING(wow64_ext_glCompressedTexSubImage1D, GL_PIXEL_UNPACK_BUFFER_BINDING, 28)
UMESHU_WOW64_BINDING(wow64_ext_glCompressedTexSubImage1DARB, GL_PIXEL_UNPACK_BUFFER_BINDING, 28)
UMESHU_WOW64_BINDING(wow64_ext_glCompressedTexSubImage2D, GL_PIXEL_UNPACK_BUFFER_BINDING, 36)
UMESHU_WOW64_BINDING(wow64_ext_glCompressedTexSubImage2DARB, GL_PIXEL_UNPACK_BUFFER_BINDING, 36)
UMESHU_WOW64_BINDING(wow64_ext_glCompressedTexSubImage3D, GL_PIXEL_UNPACK_BUFFER_BINDING, 44)
UMESHU_WOW64_BINDING(wow64_ext_glCompressedTexSubImage3DARB, GL_PIXEL_UNPACK_BUFFER_BINDING, 44)
UMESHU_WOW64_BINDING(wow64_ext_glCompressedTextureImage1DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 32)
UMESHU_WOW64_BINDING(wow64_ext_glCompressedTextureImage2DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 36)
UMESHU_WOW64_BINDING(wow64_ext_glCompressedTextureImage3DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 40)
UMESHU_WOW64_BINDING(wow64_ext_glCompressedTextureSubImage1D, GL_PIXEL_UNPACK_BUFFER_BINDING, 28)
UMESHU_WOW64_BINDING(wow64_ext_glCompressedTextureSubImage1DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 32)
UMESHU_WOW64_BINDING(wow64_ext_glCompressedTextureSubImage2D, GL_PIXEL_UNPACK_BUFFER_BINDING, 36)
UMESHU_WOW64_BINDING(wow64_ext_glCompressedTextureSubImage2DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 40)
UMESHU_WOW64_BINDING(wow64_ext_glCompressedTextureSubImage3D, GL_PIXEL_UNPACK_BUFFER_BINDING, 44)
UMESHU_WOW64_BINDING(wow64_ext_glCompressedTextureSubImage3DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 48)
UMESHU_WOW64_BINDING(wow64_ext_glConvolutionFilter1D, GL_PIXEL_UNPACK_BUFFER_BINDING, 24)
UMESHU_WOW64_BINDING(wow64_ext_glConvolutionFilter1DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 24)
UMESHU_WOW64_BINDING(wow64_ext_glConvolutionFilter2D, GL_PIXEL_UNPACK_BUFFER_BINDING, 28)
UMESHU_WOW64_BINDING(wow64_ext_glConvolutionFilter2DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 28)
UMESHU_WOW64_PTRS(wow64_ext_glConvolutionParameterfv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glConvolutionParameterfvEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glConvolutionParameteriv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glConvolutionParameterivEXT, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glConvolutionParameterxvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glCoverFillPathInstancedNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glCoverStrokePathInstancedNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glCoverageModulationTableNV)
UMESHU_WOW64_PTRS(wow64_ext_glCreateBuffers, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glCreateCommandListsNV)
UMESHU_WOW64_PTRS(wow64_ext_glCreateFramebuffers, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glCreateMemoryObjectsEXT, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glCreatePerfQueryINTEL)
UMESHU_WOW64_PTRS(wow64_ext_glCreateProgramPipelines, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glCreateQueries, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glCreateRenderbuffers, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glCreateSamplers, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glCreateSemaphoresNV)
UMESHU_WOW64_PTRS(wow64_ext_glCreateShaderProgramEXT, 0u, 8)
UMESHU_WOW64_PTR_ARRAY(wow64_ext_glCreateShaderProgramv, TRUE, FALSE, 140, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glCreateStatesNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glCreateSyncFromCLeventARB)
UMESHU_WOW64_PTRS(wow64_ext_glCreateTextures, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glCreateTransformFeedbacks, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glCreateVertexArrays, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glCullParameterdvEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glCullParameterfvEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glDebugMessageControl, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glDebugMessageControlARB, 0u, 20)
UMESHU_WOW64_UNADAPTED(wow64_ext_glDebugMessageEnableAMD)
UMESHU_WOW64_PTRS(wow64_ext_glDebugMessageInsert, 0u, 24)
UMESHU_WOW64_UNADAPTED(wow64_ext_glDebugMessageInsertAMD)
UMESHU_WOW64_PTRS(wow64_ext_glDebugMessageInsertARB, 0u, 24)
UMESHU_WOW64_UNADAPTED(wow64_ext_glDeformationMap3dSGIX)
UMESHU_WOW64_UNADAPTED(wow64_ext_glDeformationMap3fSGIX)
UMESHU_WOW64_PTRS(wow64_ext_glDeleteBuffers, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glDeleteBuffersARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glDeleteCommandListsNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glDeleteFencesAPPLE)
UMESHU_WOW64_UNADAPTED(wow64_ext_glDeleteFencesNV)
UMESHU_WOW64_PTRS(wow64_ext_glDeleteFramebuffers, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glDeleteFramebuffersEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glDeleteMemoryObjectsEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glDeleteNamedStringARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glDeleteNamesAMD)
UMESHU_WOW64_UNADAPTED(wow64_ext_glDeleteOcclusionQueriesNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glDeletePerfMonitorsAMD)
UMESHU_WOW64_PTRS(wow64_ext_glDeleteProgramPipelines, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glDeleteProgramsARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glDeleteProgramsNV)
UMESHU_WOW64_PTRS(wow64_ext_glDeleteQueries, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glDeleteQueriesARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glDeleteQueryResourceTagNV)
UMESHU_WOW64_PTRS(wow64_ext_glDeleteRenderbuffers, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glDeleteRenderbuffersEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glDeleteSamplers, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glDeleteSemaphoresEXT, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glDeleteStatesNV)
UMESHU_WOW64_PTRS(wow64_ext_glDeleteSync, 1u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glDeleteTexturesEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glDeleteTransformFeedbacks, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glDeleteTransformFeedbacksNV)
UMESHU_WOW64_PTRS(wow64_ext_glDeleteVertexArrays, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glDeleteVertexArraysAPPLE)
UMESHU_WOW64_UNADAPTED(wow64_ext_glDepthRangeArraydvNV)
UMESHU_WOW64_PTRS(wow64_ext_glDepthRangeArrayv, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glDetailTexFuncSGIS)
UMESHU_WOW64_BINDING(wow64_ext_glDrawArraysIndirect, GL_DRAW_INDIRECT_BUFFER_BINDING, 8)
UMESHU_WOW64_PTRS(wow64_ext_glDrawBuffers, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glDrawBuffersARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glDrawBuffersATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glDrawCommandsAddressNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glDrawCommandsNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glDrawCommandsStatesAddressNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glDrawCommandsStatesNV)
UMESHU_WOW64_BINDING(wow64_ext_glDrawElementsBaseVertex, GL_ELEMENT_ARRAY_BUFFER_BINDING, 16)
UMESHU_WOW64_BINDING(wow64_ext_glDrawElementsIndirect, GL_DRAW_INDIRECT_BUFFER_BINDING, 12)
UMESHU_WOW64_BINDING(wow64_ext_glDrawElementsInstanced, GL_ELEMENT_ARRAY_BUFFER_BINDING, 16)
UMESHU_WOW64_BINDING(wow64_ext_glDrawElementsInstancedARB, GL_ELEMENT_ARRAY_BUFFER_BINDING, 16)
UMESHU_WOW64_BINDING(wow64_ext_glDrawElementsInstancedBaseInstance, GL_ELEMENT_ARRAY_BUFFER_BINDING, 16)
UMESHU_WOW64_BINDING(wow64_ext_glDrawElementsInstancedBaseVertex, GL_ELEMENT_ARRAY_BUFFER_BINDING, 16)
UMESHU_WOW64_BINDING(wow64_ext_glDrawElementsInstancedBaseVertexBaseInstance, GL_ELEMENT_ARRAY_BUFFER_BINDING, 16)
UMESHU_WOW64_BINDING(wow64_ext_glDrawElementsInstancedEXT, GL_ELEMENT_ARRAY_BUFFER_BINDING, 16)
UMESHU_WOW64_BINDING(wow64_ext_glDrawRangeElements, GL_ELEMENT_ARRAY_BUFFER_BINDING, 24)
UMESHU_WOW64_BINDING(wow64_ext_glDrawRangeElementsBaseVertex, GL_ELEMENT_ARRAY_BUFFER_BINDING, 24)
UMESHU_WOW64_BINDING(wow64_ext_glDrawRangeElementsEXT, GL_ELEMENT_ARRAY_BUFFER_BINDING, 24)
UMESHU_WOW64_UNADAPTED(wow64_ext_glEGLImageTargetTexStorageEXT)
UMESHU_WOW64_UNADAPTED(wow64_ext_glEGLImageTargetTextureStorageEXT)
UMESHU_WOW64_BINDING(wow64_ext_glEdgeFlagPointerEXT, GL_ARRAY_BUFFER_BINDING, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glEdgeFlagPointerListIBM)
UMESHU_WOW64_UNADAPTED(wow64_ext_glElementPointerAPPLE)
UMESHU_WOW64_UNADAPTED(wow64_ext_glElementPointerATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glEvalCoord1xvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glEvalCoord2xvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glExecuteProgramNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glFeedbackBufferxOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glFinishAsyncSGIX)
UMESHU_WOW64_UNADAPTED(wow64_ext_glFlushVertexArrayRangeAPPLE)
UMESHU_WOW64_BINDING(wow64_ext_glFogCoordPointer, GL_ARRAY_BUFFER_BINDING, 12)
UMESHU_WOW64_BINDING(wow64_ext_glFogCoordPointerEXT, GL_ARRAY_BUFFER_BINDING, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glFogCoordPointerListIBM)
UMESHU_WOW64_PTRS(wow64_ext_glFogCoorddv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glFogCoorddvEXT, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glFogCoordfv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glFogCoordfvEXT, 0u, 4)
UMESHU_WOW64_UNADAPTED(wow64_ext_glFogCoordhvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glFogFuncSGIS)
UMESHU_WOW64_PTRS(wow64_ext_glFogxv, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glFogxvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glFragmentLightModelfvSGIX)
UMESHU_WOW64_UNADAPTED(wow64_ext_glFragmentLightModelivSGIX)
UMESHU_WOW64_UNADAPTED(wow64_ext_glFragmentLightfvSGIX)
UMESHU_WOW64_UNADAPTED(wow64_ext_glFragmentLightivSGIX)
UMESHU_WOW64_UNADAPTED(wow64_ext_glFragmentMaterialfvSGIX)
UMESHU_WOW64_UNADAPTED(wow64_ext_glFragmentMaterialivSGIX)
UMESHU_WOW64_PTRS(wow64_ext_glFramebufferDrawBuffersEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glFramebufferSampleLocationsfvARB, 0u, 16)
UMESHU_WOW64_UNADAPTED(wow64_ext_glFramebufferSampleLocationsfvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glFramebufferSamplePositionsfvAMD)
UMESHU_WOW64_PTRS(wow64_ext_glGenBuffers, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glGenBuffersARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGenFencesAPPLE)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGenFencesNV)
UMESHU_WOW64_PTRS(wow64_ext_glGenFramebuffers, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glGenFramebuffersEXT, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGenNamesAMD)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGenOcclusionQueriesNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGenPerfMonitorsAMD)
UMESHU_WOW64_PTRS(wow64_ext_glGenProgramPipelines, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glGenProgramsARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGenProgramsNV)
UMESHU_WOW64_PTRS(wow64_ext_glGenQueries, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glGenQueriesARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGenQueryResourceTagNV)
UMESHU_WOW64_PTRS(wow64_ext_glGenRenderbuffers, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glGenRenderbuffersEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glGenSamplers, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glGenSemaphoresEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glGenTexturesEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glGenTransformFeedbacks, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGenTransformFeedbacksNV)
UMESHU_WOW64_PTRS(wow64_ext_glGenVertexArrays, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGenVertexArraysAPPLE)
UMESHU_WOW64_PTRS(wow64_ext_glGetActiveAtomicCounterBufferiv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetActiveAttrib, 0u, 16, 28, 20, 24)
UMESHU_WOW64_PTRS(wow64_ext_glGetActiveAttribARB, 0u, 16, 28, 20, 24)
UMESHU_WOW64_PTRS(wow64_ext_glGetActiveSubroutineName, 0u, 20, 24)
UMESHU_WOW64_PTRS(wow64_ext_glGetActiveSubroutineUniformName, 0u, 20, 24)
UMESHU_WOW64_PTRS(wow64_ext_glGetActiveSubroutineUniformiv, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glGetActiveUniform, 0u, 16, 28, 20, 24)
UMESHU_WOW64_PTRS(wow64_ext_glGetActiveUniformARB, 0u, 16, 28, 20, 24)
UMESHU_WOW64_PTRS(wow64_ext_glGetActiveUniformBlockName, 0u, 16, 20)
UMESHU_WOW64_PTRS(wow64_ext_glGetActiveUniformBlockiv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetActiveUniformName, 0u, 16, 20)
UMESHU_WOW64_PTRS(wow64_ext_glGetActiveUniformsiv, 0u, 20, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetActiveVaryingNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetArrayObjectfvATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetArrayObjectivATI)
UMESHU_WOW64_PTRS(wow64_ext_glGetAttachedObjectsARB, 0u, 12, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetAttachedShaders, 0u, 12, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetAttribLocation, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glGetAttribLocationARB, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glGetBooleanIndexedvEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetBooleani_v, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetBufferParameteri64v, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetBufferParameteriv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetBufferParameterivARB, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetBufferParameterui64vNV)
UMESHU_WOW64_PTRS(wow64_ext_glGetBufferPointerv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetBufferPointervARB, 0u, 12)
UMESHU_WOW64_BUFDATA(wow64_ext_glGetBufferSubData, 12, 16)
UMESHU_WOW64_BUFDATA(wow64_ext_glGetBufferSubDataARB, 12, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetClipPlanef, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetClipPlanefOES)
UMESHU_WOW64_PTRS(wow64_ext_glGetClipPlanex, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetClipPlanexOES)
UMESHU_WOW64_BINDING(wow64_ext_glGetColorTable, GL_PIXEL_PACK_BUFFER_BINDING, 16)
UMESHU_WOW64_BINDING(wow64_ext_glGetColorTableEXT, GL_PIXEL_PACK_BUFFER_BINDING, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetColorTableParameterfv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetColorTableParameterfvEXT, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetColorTableParameterfvSGI)
UMESHU_WOW64_PTRS(wow64_ext_glGetColorTableParameteriv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetColorTableParameterivEXT, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetColorTableParameterivSGI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetColorTableSGI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetCombinerInputParameterfvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetCombinerInputParameterivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetCombinerOutputParameterfvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetCombinerOutputParameterivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetCombinerStageParameterfvNV)
UMESHU_WOW64_BINDING(wow64_ext_glGetCompressedMultiTexImageEXT, GL_PIXEL_PACK_BUFFER_BINDING, 16)
UMESHU_WOW64_BINDING(wow64_ext_glGetCompressedTexImage, GL_PIXEL_PACK_BUFFER_BINDING, 12)
UMESHU_WOW64_BINDING(wow64_ext_glGetCompressedTexImageARB, GL_PIXEL_PACK_BUFFER_BINDING, 12)
UMESHU_WOW64_BINDING(wow64_ext_glGetCompressedTextureImage, GL_PIXEL_PACK_BUFFER_BINDING, 16)
UMESHU_WOW64_BINDING(wow64_ext_glGetCompressedTextureImageEXT, GL_PIXEL_PACK_BUFFER_BINDING, 16)
UMESHU_WOW64_BINDING(wow64_ext_glGetCompressedTextureSubImage, GL_PIXEL_PACK_BUFFER_BINDING, 40)
UMESHU_WOW64_BINDING(wow64_ext_glGetConvolutionFilter, GL_PIXEL_PACK_BUFFER_BINDING, 16)
UMESHU_WOW64_BINDING(wow64_ext_glGetConvolutionFilterEXT, GL_PIXEL_PACK_BUFFER_BINDING, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetConvolutionParameterfv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetConvolutionParameterfvEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetConvolutionParameteriv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetConvolutionParameterivEXT, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetConvolutionParameterxvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetCoverageModulationTableNV)
UMESHU_WOW64_PTRS(wow64_ext_glGetDebugMessageLog, 0u, 20, 28, 32, 24, 12, 16)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetDebugMessageLogAMD)
UMESHU_WOW64_PTRS(wow64_ext_glGetDebugMessageLogARB, 0u, 20, 28, 32, 24, 12, 16)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetDetailTexFuncSGIS)
UMESHU_WOW64_PTRS(wow64_ext_glGetDoubleIndexedvEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetDoublei_v, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetDoublei_vEXT, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetFenceivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetFinalCombinerInputParameterfvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetFinalCombinerInputParameterivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetFirstPerfQueryIdINTEL)
UMESHU_WOW64_PTRS(wow64_ext_glGetFixedv, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetFixedvOES)
UMESHU_WOW64_PTRS(wow64_ext_glGetFloatIndexedvEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetFloati_v, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetFloati_vEXT, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetFogFuncSGIS)
UMESHU_WOW64_PTRS(wow64_ext_glGetFragDataIndex, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glGetFragDataLocation, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glGetFragDataLocationEXT, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetFragmentLightfvSGIX)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetFragmentLightivSGIX)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetFragmentMaterialfvSGIX)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetFragmentMaterialivSGIX)
UMESHU_WOW64_PTRS(wow64_ext_glGetFragmentShadingRatesEXT, 0u, 12, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetFramebufferAttachmentParameteriv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetFramebufferAttachmentParameterivEXT, 0u, 16)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetFramebufferParameterfvAMD)
UMESHU_WOW64_PTRS(wow64_ext_glGetFramebufferParameteriv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetFramebufferParameterivEXT, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetFramebufferParameterivMESA)
UMESHU_WOW64_BINDING(wow64_ext_glGetHistogram, GL_PIXEL_PACK_BUFFER_BINDING, 20)
UMESHU_WOW64_BINDING(wow64_ext_glGetHistogramEXT, GL_PIXEL_PACK_BUFFER_BINDING, 20)
UMESHU_WOW64_PTRS(wow64_ext_glGetHistogramParameterfv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetHistogramParameterfvEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetHistogramParameteriv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetHistogramParameterivEXT, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetHistogramParameterxvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetImageTransformParameterfvHP)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetImageTransformParameterivHP)
UMESHU_WOW64_PTRS(wow64_ext_glGetInfoLogARB, 0u, 16, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetInteger64i_v, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetInteger64v, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glGetIntegerIndexedvEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetIntegeri_v, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetIntegerui64i_vNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetIntegerui64vNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetInternalformatSampleivNV)
UMESHU_WOW64_PTRS(wow64_ext_glGetInternalformati64v, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glGetInternalformativ, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glGetInvariantBooleanvEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetInvariantFloatvEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetInvariantIntegervEXT, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetLightxOES)
UMESHU_WOW64_PTRS(wow64_ext_glGetLightxv, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetListParameterfvSGIX)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetListParameterivSGIX)
UMESHU_WOW64_PTRS(wow64_ext_glGetLocalConstantBooleanvEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetLocalConstantFloatvEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetLocalConstantIntegervEXT, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetMapAttribParameterfvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetMapAttribParameterivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetMapControlPointsNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetMapParameterfvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetMapParameterivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetMapxvOES)
UMESHU_WOW64_PTRS(wow64_ext_glGetMaterialxv, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetMemoryObjectDetachedResourcesuivNV)
UMESHU_WOW64_PTRS(wow64_ext_glGetMemoryObjectParameterivEXT, 0u, 12)
UMESHU_WOW64_BINDING(wow64_ext_glGetMinmax, GL_PIXEL_PACK_BUFFER_BINDING, 20)
UMESHU_WOW64_BINDING(wow64_ext_glGetMinmaxEXT, GL_PIXEL_PACK_BUFFER_BINDING, 20)
UMESHU_WOW64_PTRS(wow64_ext_glGetMinmaxParameterfv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetMinmaxParameterfvEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetMinmaxParameteriv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetMinmaxParameterivEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetMultiTexEnvfvEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetMultiTexEnvivEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetMultiTexGendvEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetMultiTexGenfvEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetMultiTexGenivEXT, 0u, 16)
UMESHU_WOW64_BINDING(wow64_ext_glGetMultiTexImageEXT, GL_PIXEL_PACK_BUFFER_BINDING, 24)
UMESHU_WOW64_PTRS(wow64_ext_glGetMultiTexLevelParameterfvEXT, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glGetMultiTexLevelParameterivEXT, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glGetMultiTexParameterIivEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetMultiTexParameterIuivEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetMultiTexParameterfvEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetMultiTexParameterivEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetMultisamplefv, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetMultisamplefvNV)
UMESHU_WOW64_PTRS(wow64_ext_glGetNamedBufferParameteri64v, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetNamedBufferParameteriv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetNamedBufferParameterivEXT, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetNamedBufferParameterui64vNV)
UMESHU_WOW64_PTRS(wow64_ext_glGetNamedBufferPointerv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetNamedBufferPointervEXT, 0u, 12)
UMESHU_WOW64_BUFDATA(wow64_ext_glGetNamedBufferSubData, 12, 16)
UMESHU_WOW64_BUFDATA(wow64_ext_glGetNamedBufferSubDataEXT, 12, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetNamedFramebufferAttachmentParameteriv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetNamedFramebufferAttachmentParameterivEXT, 0u, 16)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetNamedFramebufferParameterfvAMD)
UMESHU_WOW64_PTRS(wow64_ext_glGetNamedFramebufferParameteriv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetNamedFramebufferParameterivEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetNamedProgramLocalParameterIivEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetNamedProgramLocalParameterIuivEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetNamedProgramLocalParameterdvEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetNamedProgramLocalParameterfvEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetNamedProgramStringEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetNamedProgramivEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetNamedRenderbufferParameteriv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetNamedRenderbufferParameterivEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetNamedStringARB, 0u, 8, 20, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetNamedStringivARB, 0u, 8, 16)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetNextPerfQueryIdINTEL)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetObjectBufferfvATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetObjectBufferivATI)
UMESHU_WOW64_PTRS(wow64_ext_glGetObjectLabel, 0u, 20, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetObjectLabelEXT, 0u, 20, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetObjectParameterfvARB, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetObjectParameterivAPPLE)
UMESHU_WOW64_PTRS(wow64_ext_glGetObjectParameterivARB, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetObjectPtrLabel)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetOcclusionQueryivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetOcclusionQueryuivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetPathColorGenfvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetPathColorGenivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetPathCommandsNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetPathCoordsNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetPathDashArrayNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetPathMetricRangeNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetPathMetricsNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetPathParameterfvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetPathParameterivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetPathSpacingNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetPathTexGenfvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetPathTexGenivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetPerfCounterInfoINTEL)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetPerfMonitorCounterDataAMD)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetPerfMonitorCounterInfoAMD)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetPerfMonitorCounterStringAMD)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetPerfMonitorCountersAMD)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetPerfMonitorGroupStringAMD)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetPerfMonitorGroupsAMD)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetPerfQueryDataINTEL)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetPerfQueryIdByNameINTEL)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetPerfQueryInfoINTEL)
UMESHU_WOW64_PTRS(wow64_ext_glGetPixelMapxv, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetPixelTexGenParameterfvSGIS)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetPixelTexGenParameterivSGIS)
UMESHU_WOW64_PTRS(wow64_ext_glGetPixelTransformParameterfvEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetPixelTransformParameterivEXT, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetPointerIndexedvEXT)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetPointeri_vEXT)
UMESHU_WOW64_PTRS(wow64_ext_glGetProgramBinary, 0u, 20, 16, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetProgramEnvParameterIivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetProgramEnvParameterIuivNV)
UMESHU_WOW64_PTRS(wow64_ext_glGetProgramEnvParameterdvARB, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetProgramEnvParameterfvARB, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetProgramInfoLog, 0u, 16, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetProgramInterfaceiv, 0u, 16)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetProgramLocalParameterIivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetProgramLocalParameterIuivNV)
UMESHU_WOW64_PTRS(wow64_ext_glGetProgramLocalParameterdvARB, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetProgramLocalParameterfvARB, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetProgramNamedParameterdvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetProgramNamedParameterfvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetProgramParameterdvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetProgramParameterfvNV)
UMESHU_WOW64_PTRS(wow64_ext_glGetProgramPipelineInfoLog, 0u, 16, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetProgramPipelineiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetProgramResourceIndex, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetProgramResourceLocation, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetProgramResourceLocationIndex, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetProgramResourceName, 0u, 20, 24)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetProgramResourcefvNV)
UMESHU_WOW64_PTRS(wow64_ext_glGetProgramResourceiv, 0u, 28, 32, 20)
UMESHU_WOW64_PTRS(wow64_ext_glGetProgramStageiv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetProgramStringARB, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetProgramStringNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetProgramSubroutineParameteruivNV)
UMESHU_WOW64_PTRS(wow64_ext_glGetProgramiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetProgramivARB, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetProgramivNV)
UMESHU_WOW64_PTRS(wow64_ext_glGetQueryIndexediv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetQueryObjecti64v, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetQueryObjecti64vEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetQueryObjectiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetQueryObjectivARB, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetQueryObjectui64v, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetQueryObjectui64vEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetQueryObjectuiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetQueryObjectuivARB, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetQueryiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetQueryivARB, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetRenderbufferParameteriv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetRenderbufferParameterivEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetSamplerParameterIiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetSamplerParameterIuiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetSamplerParameterfv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetSamplerParameteriv, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetSemaphoreParameterivNV)
UMESHU_WOW64_PTRS(wow64_ext_glGetSemaphoreParameterui64vEXT, 0u, 12)
UMESHU_WOW64_BINDING(wow64_ext_glGetSeparableFilter, GL_PIXEL_PACK_BUFFER_BINDING, 20, 16, 24)
UMESHU_WOW64_BINDING(wow64_ext_glGetSeparableFilterEXT, GL_PIXEL_PACK_BUFFER_BINDING, 20, 16, 24)
UMESHU_WOW64_PTRS(wow64_ext_glGetShaderInfoLog, 0u, 16, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetShaderPrecisionFormat, 0u, 16, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetShaderSource, 0u, 12, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetShaderSourceARB, 0u, 12, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetShaderiv, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetShadingRateImagePaletteNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetShadingRateSampleLocationivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetSharpenTexFuncSGIS)
UMESHU_WOW64_PTRS(wow64_ext_glGetSubroutineIndex, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetSubroutineUniformLocation, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetSynciv, 2u, 16, 4, 20)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetTexBumpParameterfvATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetTexBumpParameterivATI)
UMESHU_WOW64_PTRS(wow64_ext_glGetTexEnvxv, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetTexEnvxvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetTexFilterFuncSGIS)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetTexGenxvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetTexLevelParameterxvOES)
UMESHU_WOW64_PTRS(wow64_ext_glGetTexParameterIiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetTexParameterIivEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetTexParameterIuiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetTexParameterIuivEXT, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetTexParameterPointervAPPLE)
UMESHU_WOW64_PTRS(wow64_ext_glGetTexParameterxv, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetTexParameterxvOES)
UMESHU_WOW64_BINDING(wow64_ext_glGetTextureImage, GL_PIXEL_PACK_BUFFER_BINDING, 24)
UMESHU_WOW64_BINDING(wow64_ext_glGetTextureImageEXT, GL_PIXEL_PACK_BUFFER_BINDING, 24)
UMESHU_WOW64_PTRS(wow64_ext_glGetTextureLevelParameterfv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetTextureLevelParameterfvEXT, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glGetTextureLevelParameteriv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetTextureLevelParameterivEXT, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glGetTextureParameterIiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetTextureParameterIivEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetTextureParameterIuiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetTextureParameterIuivEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetTextureParameterfv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetTextureParameterfvEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetTextureParameteriv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetTextureParameterivEXT, 0u, 16)
UMESHU_WOW64_BINDING(wow64_ext_glGetTextureSubImage, GL_PIXEL_PACK_BUFFER_BINDING, 48)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetTrackMatrixivNV)
UMESHU_WOW64_PTRS(wow64_ext_glGetTransformFeedbackVarying, 0u, 16, 28, 20, 24)
UMESHU_WOW64_PTRS(wow64_ext_glGetTransformFeedbackVaryingEXT, 0u, 16, 28, 20, 24)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetTransformFeedbackVaryingNV)
UMESHU_WOW64_PTRS(wow64_ext_glGetTransformFeedbacki64_v, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetTransformFeedbacki_v, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetTransformFeedbackiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetUniformBlockIndex, 0u, 8)
UMESHU_WOW64_PTR_ARRAY(wow64_ext_glGetUniformIndices, TRUE, FALSE, 140, 8, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetUniformLocation, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glGetUniformLocationARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetUniformOffsetEXT)
UMESHU_WOW64_PTRS(wow64_ext_glGetUniformSubroutineuiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetUniformdv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetUniformfv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetUniformfvARB, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetUniformi64vARB, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetUniformi64vNV)
UMESHU_WOW64_PTRS(wow64_ext_glGetUniformiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetUniformivARB, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetUniformui64vARB, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetUniformui64vNV)
UMESHU_WOW64_PTRS(wow64_ext_glGetUniformuiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetUniformuivEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetUnsignedBytei_vEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetUnsignedBytevEXT, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetVariantArrayObjectfvATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetVariantArrayObjectivATI)
UMESHU_WOW64_PTRS(wow64_ext_glGetVariantBooleanvEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetVariantFloatvEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetVariantIntegervEXT, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetVariantPointervEXT)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetVaryingLocationNV)
UMESHU_WOW64_PTRS(wow64_ext_glGetVertexArrayIndexed64iv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetVertexArrayIndexediv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetVertexArrayIntegeri_vEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetVertexArrayIntegervEXT, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetVertexArrayPointeri_vEXT)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetVertexArrayPointervEXT)
UMESHU_WOW64_PTRS(wow64_ext_glGetVertexArrayiv, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetVertexAttribArrayObjectfvATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetVertexAttribArrayObjectivATI)
UMESHU_WOW64_PTRS(wow64_ext_glGetVertexAttribIiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetVertexAttribIivEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetVertexAttribIuiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetVertexAttribIuivEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetVertexAttribLdv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetVertexAttribLdvEXT, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetVertexAttribLi64vNV)
UMESHU_WOW64_PTRS(wow64_ext_glGetVertexAttribLui64vARB, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetVertexAttribLui64vNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetVertexAttribPointervNV)
UMESHU_WOW64_PTRS(wow64_ext_glGetVertexAttribdv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetVertexAttribdvARB, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetVertexAttribdvNV)
UMESHU_WOW64_PTRS(wow64_ext_glGetVertexAttribfv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetVertexAttribfvARB, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetVertexAttribfvNV)
UMESHU_WOW64_PTRS(wow64_ext_glGetVertexAttribiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetVertexAttribivARB, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetVertexAttribivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetVideoCaptureStreamdvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetVideoCaptureStreamfvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetVideoCaptureStreamivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetVideoCaptureivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetVideoi64vNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetVideoivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetVideoui64vNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetVideouivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glGetVkProcAddrNV)
UMESHU_WOW64_BINDING(wow64_ext_glGetnColorTable, GL_PIXEL_PACK_BUFFER_BINDING, 20)
UMESHU_WOW64_BINDING(wow64_ext_glGetnColorTableARB, GL_PIXEL_PACK_BUFFER_BINDING, 20)
UMESHU_WOW64_BINDING(wow64_ext_glGetnCompressedTexImage, GL_PIXEL_PACK_BUFFER_BINDING, 16)
UMESHU_WOW64_BINDING(wow64_ext_glGetnCompressedTexImageARB, GL_PIXEL_PACK_BUFFER_BINDING, 16)
UMESHU_WOW64_BINDING(wow64_ext_glGetnConvolutionFilter, GL_PIXEL_PACK_BUFFER_BINDING, 20)
UMESHU_WOW64_BINDING(wow64_ext_glGetnConvolutionFilterARB, GL_PIXEL_PACK_BUFFER_BINDING, 20)
UMESHU_WOW64_BINDING(wow64_ext_glGetnHistogram, GL_PIXEL_PACK_BUFFER_BINDING, 24)
UMESHU_WOW64_BINDING(wow64_ext_glGetnHistogramARB, GL_PIXEL_PACK_BUFFER_BINDING, 24)
UMESHU_WOW64_PTRS(wow64_ext_glGetnMapdv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetnMapdvARB, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetnMapfv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetnMapfvARB, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetnMapiv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetnMapivARB, 0u, 16)
UMESHU_WOW64_BINDING(wow64_ext_glGetnMinmax, GL_PIXEL_PACK_BUFFER_BINDING, 24)
UMESHU_WOW64_BINDING(wow64_ext_glGetnMinmaxARB, GL_PIXEL_PACK_BUFFER_BINDING, 24)
UMESHU_WOW64_PTRS(wow64_ext_glGetnPixelMapfv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetnPixelMapfvARB, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetnPixelMapuiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetnPixelMapuivARB, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetnPixelMapusv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetnPixelMapusvARB, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glGetnPolygonStipple, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glGetnPolygonStippleARB, 0u, 8)
UMESHU_WOW64_BINDING(wow64_ext_glGetnSeparableFilter, GL_PIXEL_PACK_BUFFER_BINDING, 28, 20, 32)
UMESHU_WOW64_BINDING(wow64_ext_glGetnSeparableFilterARB, GL_PIXEL_PACK_BUFFER_BINDING, 28, 20, 32)
UMESHU_WOW64_BINDING(wow64_ext_glGetnTexImage, GL_PIXEL_PACK_BUFFER_BINDING, 24)
UMESHU_WOW64_BINDING(wow64_ext_glGetnTexImageARB, GL_PIXEL_PACK_BUFFER_BINDING, 24)
UMESHU_WOW64_PTRS(wow64_ext_glGetnUniformdv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetnUniformdvARB, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetnUniformfv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetnUniformfvARB, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetnUniformi64vARB, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetnUniformiv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetnUniformivARB, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetnUniformui64vARB, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetnUniformuiv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glGetnUniformuivARB, 0u, 16)
UMESHU_WOW64_UNADAPTED(wow64_ext_glIglooInterfaceSGIX)
UMESHU_WOW64_UNADAPTED(wow64_ext_glImageTransformParameterfvHP)
UMESHU_WOW64_UNADAPTED(wow64_ext_glImageTransformParameterivHP)
UMESHU_WOW64_UNADAPTED(wow64_ext_glImportMemoryWin32HandleEXT)
UMESHU_WOW64_UNADAPTED(wow64_ext_glImportMemoryWin32NameEXT)
UMESHU_WOW64_UNADAPTED(wow64_ext_glImportSemaphoreWin32HandleEXT)
UMESHU_WOW64_UNADAPTED(wow64_ext_glImportSemaphoreWin32NameEXT)
UMESHU_WOW64_UNADAPTED(wow64_ext_glImportSyncEXT)
UMESHU_WOW64_BINDING(wow64_ext_glIndexPointerEXT, GL_ARRAY_BUFFER_BINDING, 16)
UMESHU_WOW64_UNADAPTED(wow64_ext_glIndexPointerListIBM)
UMESHU_WOW64_UNADAPTED(wow64_ext_glIndexxvOES)
UMESHU_WOW64_PTRS(wow64_ext_glInsertEventMarkerEXT, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glInstrumentsBufferSGIX)
UMESHU_WOW64_PTRS(wow64_ext_glInvalidateFramebuffer, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glInvalidateNamedFramebufferData, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glInvalidateNamedFramebufferSubData, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glInvalidateSubFramebuffer, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glIsNamedStringARB, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glIsSync, 1u, 4)
UMESHU_WOW64_UNADAPTED(wow64_ext_glLGPUNamedBufferSubDataNVX)
UMESHU_WOW64_PTRS(wow64_ext_glLabelObjectEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glLightModelxv, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glLightModelxvOES)
UMESHU_WOW64_PTRS(wow64_ext_glLightxv, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glLightxvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glListDrawCommandsStatesClientNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glListParameterfvSGIX)
UMESHU_WOW64_UNADAPTED(wow64_ext_glListParameterivSGIX)
UMESHU_WOW64_PTRS(wow64_ext_glLoadMatrixx, 0u, 4)
UMESHU_WOW64_UNADAPTED(wow64_ext_glLoadMatrixxOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glLoadProgramNV)
UMESHU_WOW64_PTRS(wow64_ext_glLoadTransposeMatrixd, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glLoadTransposeMatrixdARB, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glLoadTransposeMatrixf, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glLoadTransposeMatrixfARB, 0u, 4)
UMESHU_WOW64_UNADAPTED(wow64_ext_glLoadTransposeMatrixxOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMTexCoord2fvSGIS)
UMESHU_WOW64_PTR0(wow64_ext_glMapBuffer)
UMESHU_WOW64_PTR0(wow64_ext_glMapBufferARB)
UMESHU_WOW64_PTR0(wow64_ext_glMapBufferRange)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMapControlPointsNV)
UMESHU_WOW64_PTR0(wow64_ext_glMapNamedBuffer)
UMESHU_WOW64_PTR0(wow64_ext_glMapNamedBufferEXT)
UMESHU_WOW64_PTR0(wow64_ext_glMapNamedBufferRange)
UMESHU_WOW64_PTR0(wow64_ext_glMapNamedBufferRangeEXT)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMapObjectBufferATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMapParameterfvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMapParameterivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMapTexture2DINTEL)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMapVertexAttrib1dAPPLE)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMapVertexAttrib1fAPPLE)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMapVertexAttrib2dAPPLE)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMapVertexAttrib2fAPPLE)
UMESHU_WOW64_PTRS(wow64_ext_glMaterialxv, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMaterialxvOES)
UMESHU_WOW64_BINDING(wow64_ext_glMatrixIndexPointerARB, GL_ARRAY_BUFFER_BINDING, 16)
UMESHU_WOW64_PTRS(wow64_ext_glMatrixIndexubvARB, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glMatrixIndexuivARB, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glMatrixIndexusvARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMatrixLoad3x2fNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMatrixLoad3x3fNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMatrixLoadTranspose3x3fNV)
UMESHU_WOW64_PTRS(wow64_ext_glMatrixLoadTransposedEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glMatrixLoadTransposefEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glMatrixLoaddEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glMatrixLoadfEXT, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMatrixMult3x2fNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMatrixMult3x3fNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMatrixMultTranspose3x3fNV)
UMESHU_WOW64_PTRS(wow64_ext_glMatrixMultTransposedEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glMatrixMultTransposefEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glMatrixMultdEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glMatrixMultfEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glMemoryObjectParameterivEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glMultMatrixx, 0u, 4)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultMatrixxOES)
UMESHU_WOW64_PTRS(wow64_ext_glMultTransposeMatrixd, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glMultTransposeMatrixdARB, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glMultTransposeMatrixf, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glMultTransposeMatrixfARB, 0u, 4)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultTransposeMatrixxOES)
UMESHU_WOW64_PTRS(wow64_ext_glMultiDrawArrays, 0u, 12, 8)
UMESHU_WOW64_PTRS(wow64_ext_glMultiDrawArraysEXT, 0u, 12, 8)
UMESHU_WOW64_BINDING(wow64_ext_glMultiDrawArraysIndirect, GL_DRAW_INDIRECT_BUFFER_BINDING, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiDrawArraysIndirectAMD)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiDrawArraysIndirectBindlessCountNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiDrawArraysIndirectBindlessNV)
UMESHU_WOW64_BINDING(wow64_ext_glMultiDrawArraysIndirectCount, GL_DRAW_INDIRECT_BUFFER_BINDING, 8)
UMESHU_WOW64_BINDING(wow64_ext_glMultiDrawArraysIndirectCountARB, GL_DRAW_INDIRECT_BUFFER_BINDING, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiDrawElementArrayAPPLE)
UMESHU_WOW64_PTR_ARRAY(wow64_ext_glMultiDrawElements, TRUE, TRUE, 144, 20, 8)
UMESHU_WOW64_PTR_ARRAY(wow64_ext_glMultiDrawElementsBaseVertex, TRUE, TRUE, 144, 20, 24, 8)
UMESHU_WOW64_PTR_ARRAY(wow64_ext_glMultiDrawElementsEXT, TRUE, TRUE, 144, 20, 8)
UMESHU_WOW64_BINDING(wow64_ext_glMultiDrawElementsIndirect, GL_DRAW_INDIRECT_BUFFER_BINDING, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiDrawElementsIndirectAMD)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiDrawElementsIndirectBindlessCountNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiDrawElementsIndirectBindlessNV)
UMESHU_WOW64_BINDING(wow64_ext_glMultiDrawElementsIndirectCount, GL_DRAW_INDIRECT_BUFFER_BINDING, 12)
UMESHU_WOW64_BINDING(wow64_ext_glMultiDrawElementsIndirectCountARB, GL_DRAW_INDIRECT_BUFFER_BINDING, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiDrawRangeElementArrayAPPLE)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiModeDrawArraysIBM)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiModeDrawElementsIBM)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiTexCoord1bvOES)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord1dv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord1dvARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiTexCoord1dvSGIS)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord1fv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord1fvARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiTexCoord1fvSGIS)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiTexCoord1hvNV)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord1iv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord1ivARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiTexCoord1ivSGIS)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord1sv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord1svARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiTexCoord1svSGIS)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiTexCoord1xvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiTexCoord2bvOES)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord2dv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord2dvARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiTexCoord2dvSGIS)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord2fv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord2fvARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiTexCoord2fvSGIS)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiTexCoord2hvNV)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord2iv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord2ivARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiTexCoord2ivSGIS)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord2sv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord2svARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiTexCoord2svSGIS)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiTexCoord2xvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiTexCoord3bvOES)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord3dv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord3dvARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiTexCoord3dvSGIS)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord3fv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord3fvARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiTexCoord3fvSGIS)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiTexCoord3hvNV)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord3iv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord3ivARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiTexCoord3ivSGIS)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord3sv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord3svARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiTexCoord3svSGIS)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiTexCoord3xvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiTexCoord4bvOES)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord4dv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord4dvARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiTexCoord4dvSGIS)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord4fv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord4fvARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiTexCoord4fvSGIS)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiTexCoord4hvNV)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord4iv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord4ivARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiTexCoord4ivSGIS)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord4sv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoord4svARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiTexCoord4svSGIS)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiTexCoord4xvOES)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoordP1uiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoordP2uiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoordP3uiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexCoordP4uiv, 0u, 12)
UMESHU_WOW64_BINDING(wow64_ext_glMultiTexCoordPointerEXT, GL_ARRAY_BUFFER_BINDING, 20)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMultiTexCoordPointerSGIS)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexEnvfvEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexEnvivEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexGendvEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexGenfvEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexGenivEXT, 0u, 16)
UMESHU_WOW64_BINDING(wow64_ext_glMultiTexImage1DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 36)
UMESHU_WOW64_BINDING(wow64_ext_glMultiTexImage2DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 40)
UMESHU_WOW64_BINDING(wow64_ext_glMultiTexImage3DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 44)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexParameterIivEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexParameterIuivEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexParameterfvEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glMultiTexParameterivEXT, 0u, 16)
UMESHU_WOW64_BINDING(wow64_ext_glMultiTexSubImage1DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 32)
UMESHU_WOW64_BINDING(wow64_ext_glMultiTexSubImage2DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 40)
UMESHU_WOW64_BINDING(wow64_ext_glMultiTexSubImage3DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 48)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMulticastBufferSubDataNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMulticastFramebufferSampleLocationsfvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMulticastGetQueryObjecti64vNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMulticastGetQueryObjectivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMulticastGetQueryObjectui64vNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMulticastGetQueryObjectuivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMulticastScissorArrayvNVX)
UMESHU_WOW64_UNADAPTED(wow64_ext_glMulticastViewportArrayvNVX)
UMESHU_WOW64_BUFDATA(wow64_ext_glNamedBufferData, 8, 12)
UMESHU_WOW64_BUFDATA(wow64_ext_glNamedBufferDataEXT, 8, 12)
UMESHU_WOW64_BUFDATA(wow64_ext_glNamedBufferStorage, 8, 12)
UMESHU_WOW64_BUFDATA(wow64_ext_glNamedBufferStorageEXT, 8, 12)
UMESHU_WOW64_BUFDATA(wow64_ext_glNamedBufferSubData, 12, 16)
UMESHU_WOW64_BUFDATA(wow64_ext_glNamedBufferSubDataEXT, 12, 16)
UMESHU_WOW64_PTRS(wow64_ext_glNamedFramebufferDrawBuffers, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glNamedFramebufferSampleLocationsfvARB, 0u, 16)
UMESHU_WOW64_UNADAPTED(wow64_ext_glNamedFramebufferSampleLocationsfvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glNamedFramebufferSamplePositionsfvAMD)
UMESHU_WOW64_PTRS(wow64_ext_glNamedProgramLocalParameter4dvEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glNamedProgramLocalParameter4fvEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glNamedProgramLocalParameterI4ivEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glNamedProgramLocalParameterI4uivEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glNamedProgramLocalParameters4fvEXT, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glNamedProgramLocalParametersI4ivEXT, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glNamedProgramLocalParametersI4uivEXT, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glNamedProgramStringEXT, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glNamedStringARB, 0u, 12, 20)
UMESHU_WOW64_UNADAPTED(wow64_ext_glNewObjectBufferATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glNormal3fVertex3fvSUN)
UMESHU_WOW64_UNADAPTED(wow64_ext_glNormal3hvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glNormal3xvOES)
UMESHU_WOW64_PTRS(wow64_ext_glNormalP3uiv, 0u, 8)
UMESHU_WOW64_BINDING(wow64_ext_glNormalPointerEXT, GL_ARRAY_BUFFER_BINDING, 16)
UMESHU_WOW64_UNADAPTED(wow64_ext_glNormalPointerListIBM)
UMESHU_WOW64_UNADAPTED(wow64_ext_glNormalPointervINTEL)
UMESHU_WOW64_UNADAPTED(wow64_ext_glNormalStream3bvATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glNormalStream3dvATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glNormalStream3fvATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glNormalStream3ivATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glNormalStream3svATI)
UMESHU_WOW64_PTRS(wow64_ext_glObjectLabel, 0u, 16)
UMESHU_WOW64_UNADAPTED(wow64_ext_glObjectPtrLabel)
UMESHU_WOW64_PTRS(wow64_ext_glPatchParameterfv, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glPathColorGenNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glPathCommandsNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glPathCoordsNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glPathDashArrayNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glPathGlyphIndexArrayNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glPathGlyphIndexRangeNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glPathGlyphRangeNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glPathGlyphsNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glPathMemoryGlyphIndexArrayNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glPathParameterfvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glPathParameterivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glPathStringNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glPathSubCommandsNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glPathSubCoordsNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glPathTexGenNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glPixelDataRangeNV)
UMESHU_WOW64_PTRS(wow64_ext_glPixelMapx, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glPixelTexGenParameterfvSGIS)
UMESHU_WOW64_UNADAPTED(wow64_ext_glPixelTexGenParameterivSGIS)
UMESHU_WOW64_PTRS(wow64_ext_glPixelTransformParameterfvEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glPixelTransformParameterivEXT, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glPointAlongPathNV)
UMESHU_WOW64_PTRS(wow64_ext_glPointParameterfv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glPointParameterfvARB, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glPointParameterfvEXT, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glPointParameterfvSGIS)
UMESHU_WOW64_PTRS(wow64_ext_glPointParameteriv, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glPointParameterivNV)
UMESHU_WOW64_PTRS(wow64_ext_glPointParameterxv, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glPointParameterxvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glPollAsyncSGIX)
UMESHU_WOW64_UNADAPTED(wow64_ext_glPollInstrumentsSGIX)
UMESHU_WOW64_PTRS(wow64_ext_glPrioritizeTexturesEXT, 0u, 12, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glPrioritizeTexturesxOES)
UMESHU_WOW64_PTRS(wow64_ext_glProgramBinary, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramBufferParametersIivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramBufferParametersIuivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramBufferParametersfvNV)
UMESHU_WOW64_PTRS(wow64_ext_glProgramEnvParameter4dvARB, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glProgramEnvParameter4fvARB, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramEnvParameterI4ivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramEnvParameterI4uivNV)
UMESHU_WOW64_PTRS(wow64_ext_glProgramEnvParameters4fvEXT, 0u, 16)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramEnvParametersI4ivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramEnvParametersI4uivNV)
UMESHU_WOW64_PTRS(wow64_ext_glProgramLocalParameter4dvARB, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glProgramLocalParameter4fvARB, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramLocalParameterI4ivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramLocalParameterI4uivNV)
UMESHU_WOW64_PTRS(wow64_ext_glProgramLocalParameters4fvEXT, 0u, 16)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramLocalParametersI4ivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramLocalParametersI4uivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramNamedParameter4dNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramNamedParameter4dvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramNamedParameter4fNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramNamedParameter4fvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramParameter4dvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramParameter4fvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramParameters4dvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramParameters4fvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramPathFragmentInputGenNV)
UMESHU_WOW64_PTRS(wow64_ext_glProgramStringARB, 0u, 16)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramSubroutineParametersuivNV)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform1dv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform1dvEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform1fv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform1fvEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform1i64vARB, 0u, 16)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramUniform1i64vNV)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform1iv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform1ivEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform1ui64vARB, 0u, 16)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramUniform1ui64vNV)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform1uiv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform1uivEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform2dv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform2dvEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform2fv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform2fvEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform2i64vARB, 0u, 16)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramUniform2i64vNV)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform2iv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform2ivEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform2ui64vARB, 0u, 16)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramUniform2ui64vNV)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform2uiv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform2uivEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform3dv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform3dvEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform3fv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform3fvEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform3i64vARB, 0u, 16)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramUniform3i64vNV)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform3iv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform3ivEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform3ui64vARB, 0u, 16)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramUniform3ui64vNV)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform3uiv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform3uivEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform4dv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform4dvEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform4fv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform4fvEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform4i64vARB, 0u, 16)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramUniform4i64vNV)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform4iv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform4ivEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform4ui64vARB, 0u, 16)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramUniform4ui64vNV)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform4uiv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniform4uivEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformHandleui64vARB, 0u, 16)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramUniformHandleui64vNV)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix2dv, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix2dvEXT, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix2fv, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix2fvEXT, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix2x3dv, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix2x3dvEXT, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix2x3fv, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix2x3fvEXT, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix2x4dv, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix2x4dvEXT, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix2x4fv, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix2x4fvEXT, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix3dv, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix3dvEXT, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix3fv, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix3fvEXT, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix3x2dv, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix3x2dvEXT, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix3x2fv, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix3x2fvEXT, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix3x4dv, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix3x4dvEXT, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix3x4fv, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix3x4fvEXT, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix4dv, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix4dvEXT, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix4fv, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix4fvEXT, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix4x2dv, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix4x2dvEXT, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix4x2fv, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix4x2fvEXT, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix4x3dv, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix4x3dvEXT, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix4x3fv, 0u, 20)
UMESHU_WOW64_PTRS(wow64_ext_glProgramUniformMatrix4x3fvEXT, 0u, 20)
UMESHU_WOW64_UNADAPTED(wow64_ext_glProgramUniformui64vNV)
UMESHU_WOW64_PTRS(wow64_ext_glPushDebugGroup, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glPushGroupMarkerEXT, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glQueryMatrixxOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glQueryResourceNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glQueryResourceTagNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glRasterPos2xvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glRasterPos3xvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glRasterPos4xvOES)
UMESHU_WOW64_BINDING(wow64_ext_glReadnPixels, GL_PIXEL_PACK_BUFFER_BINDING, 32)
UMESHU_WOW64_BINDING(wow64_ext_glReadnPixelsARB, GL_PIXEL_PACK_BUFFER_BINDING, 32)
UMESHU_WOW64_UNADAPTED(wow64_ext_glRectxvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glReferencePlaneSGIX)
UMESHU_WOW64_UNADAPTED(wow64_ext_glReplacementCodePointerSUN)
UMESHU_WOW64_UNADAPTED(wow64_ext_glReplacementCodeubvSUN)
UMESHU_WOW64_UNADAPTED(wow64_ext_glReplacementCodeuiColor3fVertex3fvSUN)
UMESHU_WOW64_UNADAPTED(wow64_ext_glReplacementCodeuiColor4fNormal3fVertex3fvSUN)
UMESHU_WOW64_UNADAPTED(wow64_ext_glReplacementCodeuiColor4ubVertex3fvSUN)
UMESHU_WOW64_UNADAPTED(wow64_ext_glReplacementCodeuiNormal3fVertex3fvSUN)
UMESHU_WOW64_UNADAPTED(wow64_ext_glReplacementCodeuiTexCoord2fColor4fNormal3fVertex3fvSUN)
UMESHU_WOW64_UNADAPTED(wow64_ext_glReplacementCodeuiTexCoord2fNormal3fVertex3fvSUN)
UMESHU_WOW64_UNADAPTED(wow64_ext_glReplacementCodeuiTexCoord2fVertex3fvSUN)
UMESHU_WOW64_UNADAPTED(wow64_ext_glReplacementCodeuiVertex3fvSUN)
UMESHU_WOW64_UNADAPTED(wow64_ext_glReplacementCodeuivSUN)
UMESHU_WOW64_UNADAPTED(wow64_ext_glReplacementCodeusvSUN)
UMESHU_WOW64_UNADAPTED(wow64_ext_glRequestResidentProgramsNV)
UMESHU_WOW64_PTRS(wow64_ext_glSamplerParameterIiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glSamplerParameterIuiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glSamplerParameterfv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glSamplerParameteriv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glScissorArrayv, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glScissorExclusiveArrayvNV)
UMESHU_WOW64_PTRS(wow64_ext_glScissorIndexedv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glSecondaryColor3bv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glSecondaryColor3bvEXT, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glSecondaryColor3dv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glSecondaryColor3dvEXT, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glSecondaryColor3fv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glSecondaryColor3fvEXT, 0u, 4)
UMESHU_WOW64_UNADAPTED(wow64_ext_glSecondaryColor3hvNV)
UMESHU_WOW64_PTRS(wow64_ext_glSecondaryColor3iv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glSecondaryColor3ivEXT, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glSecondaryColor3sv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glSecondaryColor3svEXT, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glSecondaryColor3ubv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glSecondaryColor3ubvEXT, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glSecondaryColor3uiv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glSecondaryColor3uivEXT, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glSecondaryColor3usv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glSecondaryColor3usvEXT, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glSecondaryColorP3uiv, 0u, 8)
UMESHU_WOW64_BINDING(wow64_ext_glSecondaryColorPointer, GL_ARRAY_BUFFER_BINDING, 16)
UMESHU_WOW64_BINDING(wow64_ext_glSecondaryColorPointerEXT, GL_ARRAY_BUFFER_BINDING, 16)
UMESHU_WOW64_UNADAPTED(wow64_ext_glSecondaryColorPointerListIBM)
UMESHU_WOW64_UNADAPTED(wow64_ext_glSelectPerfMonitorCountersAMD)
UMESHU_WOW64_UNADAPTED(wow64_ext_glSemaphoreParameterivNV)
UMESHU_WOW64_PTRS(wow64_ext_glSemaphoreParameterui64vEXT, 0u, 12)
UMESHU_WOW64_BINDING(wow64_ext_glSeparableFilter2D, GL_PIXEL_UNPACK_BUFFER_BINDING, 32, 28)
UMESHU_WOW64_BINDING(wow64_ext_glSeparableFilter2DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 32, 28)
UMESHU_WOW64_UNADAPTED(wow64_ext_glSetFragmentShaderConstantATI)
UMESHU_WOW64_PTRS(wow64_ext_glSetInvariantEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glSetLocalConstantEXT, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glSetMultisamplefvAMD)
UMESHU_WOW64_PTRS(wow64_ext_glShaderBinary, 0u, 16, 8)
UMESHU_WOW64_PTR_ARRAY(wow64_ext_glShaderSource, TRUE, FALSE, 140, 8, 16)
UMESHU_WOW64_PTR_ARRAY(wow64_ext_glShaderSourceARB, TRUE, FALSE, 140, 8, 16)
UMESHU_WOW64_UNADAPTED(wow64_ext_glShadingRateImagePaletteNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glShadingRateSampleOrderCustomNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glSharpenTexFuncSGIS)
UMESHU_WOW64_PTRS(wow64_ext_glSignalSemaphoreEXT, 0u, 12, 24, 20)
UMESHU_WOW64_UNADAPTED(wow64_ext_glSignalSemaphoreui64NVX)
UMESHU_WOW64_PTRS(wow64_ext_glSpecializeShader, 0u, 16, 20, 8)
UMESHU_WOW64_PTRS(wow64_ext_glSpecializeShaderARB, 0u, 16, 20, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glSpriteParameterfvSGIX)
UMESHU_WOW64_UNADAPTED(wow64_ext_glSpriteParameterivSGIX)
UMESHU_WOW64_UNADAPTED(wow64_ext_glStencilFillPathInstancedNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glStencilStrokePathInstancedNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glStencilThenCoverFillPathInstancedNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glStencilThenCoverStrokePathInstancedNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glStringMarkerGREMEDY)
UMESHU_WOW64_PTRS(wow64_ext_glTangent3bvEXT, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glTangent3dvEXT, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glTangent3fvEXT, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glTangent3ivEXT, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glTangent3svEXT, 0u, 4)
UMESHU_WOW64_BINDING(wow64_ext_glTangentPointerEXT, GL_ARRAY_BUFFER_BINDING, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTexBumpParameterfvATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTexBumpParameterivATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTexCoord1bvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTexCoord1hvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTexCoord1xvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTexCoord2bvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTexCoord2fColor3fVertex3fvSUN)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTexCoord2fColor4fNormal3fVertex3fvSUN)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTexCoord2fColor4ubVertex3fvSUN)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTexCoord2fNormal3fVertex3fvSUN)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTexCoord2fVertex3fvSUN)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTexCoord2hvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTexCoord2xvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTexCoord3bvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTexCoord3hvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTexCoord3xvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTexCoord4bvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTexCoord4fColor4fNormal3fVertex4fvSUN)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTexCoord4fVertex4fvSUN)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTexCoord4hvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTexCoord4xvOES)
UMESHU_WOW64_PTRS(wow64_ext_glTexCoordP1uiv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glTexCoordP2uiv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glTexCoordP3uiv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glTexCoordP4uiv, 0u, 8)
UMESHU_WOW64_BINDING(wow64_ext_glTexCoordPointerEXT, GL_ARRAY_BUFFER_BINDING, 20)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTexCoordPointerListIBM)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTexCoordPointervINTEL)
UMESHU_WOW64_PTRS(wow64_ext_glTexEnvxv, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTexEnvxvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTexFilterFuncSGIS)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTexGenxvOES)
UMESHU_WOW64_BINDING(wow64_ext_glTexImage3D, GL_PIXEL_UNPACK_BUFFER_BINDING, 40)
UMESHU_WOW64_BINDING(wow64_ext_glTexImage3DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 40)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTexImage4DSGIS)
UMESHU_WOW64_PTRS(wow64_ext_glTexParameterIiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glTexParameterIivEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glTexParameterIuiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glTexParameterIuivEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glTexParameterxv, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTexParameterxvOES)
UMESHU_WOW64_BINDING(wow64_ext_glTexSubImage1DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 28)
UMESHU_WOW64_BINDING(wow64_ext_glTexSubImage2DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 36)
UMESHU_WOW64_BINDING(wow64_ext_glTexSubImage3D, GL_PIXEL_UNPACK_BUFFER_BINDING, 44)
UMESHU_WOW64_BINDING(wow64_ext_glTexSubImage3DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 44)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTexSubImage4DSGIS)
UMESHU_WOW64_BINDING(wow64_ext_glTextureImage1DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 36)
UMESHU_WOW64_BINDING(wow64_ext_glTextureImage2DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 40)
UMESHU_WOW64_BINDING(wow64_ext_glTextureImage3DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 44)
UMESHU_WOW64_PTRS(wow64_ext_glTextureParameterIiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glTextureParameterIivEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glTextureParameterIuiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glTextureParameterIuivEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glTextureParameterfv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glTextureParameterfvEXT, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glTextureParameteriv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glTextureParameterivEXT, 0u, 16)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTextureRangeAPPLE)
UMESHU_WOW64_BINDING(wow64_ext_glTextureSubImage1D, GL_PIXEL_UNPACK_BUFFER_BINDING, 28)
UMESHU_WOW64_BINDING(wow64_ext_glTextureSubImage1DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 32)
UMESHU_WOW64_BINDING(wow64_ext_glTextureSubImage2D, GL_PIXEL_UNPACK_BUFFER_BINDING, 36)
UMESHU_WOW64_BINDING(wow64_ext_glTextureSubImage2DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 40)
UMESHU_WOW64_BINDING(wow64_ext_glTextureSubImage3D, GL_PIXEL_UNPACK_BUFFER_BINDING, 44)
UMESHU_WOW64_BINDING(wow64_ext_glTextureSubImage3DEXT, GL_PIXEL_UNPACK_BUFFER_BINDING, 48)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTransformFeedbackAttribsNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTransformFeedbackStreamAttribsNV)
UMESHU_WOW64_PTR_ARRAY(wow64_ext_glTransformFeedbackVaryings, TRUE, FALSE, 140, 8)
UMESHU_WOW64_PTR_ARRAY(wow64_ext_glTransformFeedbackVaryingsEXT, TRUE, FALSE, 140, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTransformFeedbackVaryingsNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glTransformPathNV)
UMESHU_WOW64_PTRS(wow64_ext_glUniform1dv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glUniform1fv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glUniform1fvARB, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glUniform1i64vARB, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glUniform1i64vNV)
UMESHU_WOW64_PTRS(wow64_ext_glUniform1iv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glUniform1ivARB, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glUniform1ui64vARB, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glUniform1ui64vNV)
UMESHU_WOW64_PTRS(wow64_ext_glUniform1uiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glUniform1uivEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glUniform2dv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glUniform2fv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glUniform2fvARB, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glUniform2i64vARB, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glUniform2i64vNV)
UMESHU_WOW64_PTRS(wow64_ext_glUniform2iv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glUniform2ivARB, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glUniform2ui64vARB, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glUniform2ui64vNV)
UMESHU_WOW64_PTRS(wow64_ext_glUniform2uiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glUniform2uivEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glUniform3dv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glUniform3fv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glUniform3fvARB, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glUniform3i64vARB, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glUniform3i64vNV)
UMESHU_WOW64_PTRS(wow64_ext_glUniform3iv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glUniform3ivARB, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glUniform3ui64vARB, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glUniform3ui64vNV)
UMESHU_WOW64_PTRS(wow64_ext_glUniform3uiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glUniform3uivEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glUniform4dv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glUniform4fv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glUniform4fvARB, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glUniform4i64vARB, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glUniform4i64vNV)
UMESHU_WOW64_PTRS(wow64_ext_glUniform4iv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glUniform4ivARB, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glUniform4ui64vARB, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glUniform4ui64vNV)
UMESHU_WOW64_PTRS(wow64_ext_glUniform4uiv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glUniform4uivEXT, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glUniformHandleui64vARB, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glUniformHandleui64vNV)
UMESHU_WOW64_PTRS(wow64_ext_glUniformMatrix2dv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glUniformMatrix2fv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glUniformMatrix2fvARB, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glUniformMatrix2x3dv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glUniformMatrix2x3fv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glUniformMatrix2x4dv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glUniformMatrix2x4fv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glUniformMatrix3dv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glUniformMatrix3fv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glUniformMatrix3fvARB, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glUniformMatrix3x2dv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glUniformMatrix3x2fv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glUniformMatrix3x4dv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glUniformMatrix3x4fv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glUniformMatrix4dv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glUniformMatrix4fv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glUniformMatrix4fvARB, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glUniformMatrix4x2dv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glUniformMatrix4x2fv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glUniformMatrix4x3dv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glUniformMatrix4x3fv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glUniformSubroutinesuiv, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_glUniformui64vNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glUpdateObjectBufferATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVDPAUGetSurfaceivNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVDPAUInitNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVDPAUMapSurfacesNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVDPAURegisterOutputSurfaceNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVDPAURegisterVideoSurfaceNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVDPAURegisterVideoSurfaceWithPictureStructureNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVDPAUUnmapSurfacesNV)
UMESHU_WOW64_BINDING(wow64_ext_glVariantPointerEXT, GL_ARRAY_BUFFER_BINDING, 16)
UMESHU_WOW64_PTRS(wow64_ext_glVariantbvEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVariantdvEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVariantfvEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVariantivEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVariantsvEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVariantubvEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVariantuivEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVariantusvEXT, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertex2bvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertex2hvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertex2xvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertex3bvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertex3hvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertex3xvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertex4bvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertex4hvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertex4xvOES)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexArrayRangeAPPLE)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexArrayRangeNV)
UMESHU_WOW64_PTR_ARRAY(wow64_ext_glVertexArrayVertexBuffers, FALSE, FALSE, 148, 12, 16, 24)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib1dv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib1dvARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttrib1dvNV)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib1fv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib1fvARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttrib1fvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttrib1hvNV)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib1sv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib1svARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttrib1svNV)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib2dv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib2dvARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttrib2dvNV)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib2fv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib2fvARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttrib2fvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttrib2hvNV)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib2sv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib2svARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttrib2svNV)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib3dv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib3dvARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttrib3dvNV)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib3fv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib3fvARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttrib3fvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttrib3hvNV)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib3sv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib3svARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttrib3svNV)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib4Nbv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib4NbvARB, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib4Niv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib4NivARB, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib4Nsv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib4NsvARB, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib4Nubv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib4NubvARB, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib4Nuiv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib4NuivARB, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib4Nusv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib4NusvARB, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib4bv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib4bvARB, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib4dv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib4dvARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttrib4dvNV)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib4fv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib4fvARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttrib4fvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttrib4hvNV)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib4iv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib4ivARB, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib4sv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib4svARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttrib4svNV)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib4ubv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib4ubvARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttrib4ubvNV)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib4uiv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib4uivARB, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib4usv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttrib4usvARB, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribI1iv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribI1ivEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribI1uiv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribI1uivEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribI2iv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribI2ivEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribI2uiv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribI2uivEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribI3iv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribI3ivEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribI3uiv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribI3uivEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribI4bv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribI4bvEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribI4iv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribI4ivEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribI4sv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribI4svEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribI4ubv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribI4ubvEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribI4uiv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribI4uivEXT, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribI4usv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribI4usvEXT, 0u, 8)
UMESHU_WOW64_BINDING(wow64_ext_glVertexAttribIPointer, GL_ARRAY_BUFFER_BINDING, 20)
UMESHU_WOW64_BINDING(wow64_ext_glVertexAttribIPointerEXT, GL_ARRAY_BUFFER_BINDING, 20)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribL1dv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribL1dvEXT, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttribL1i64vNV)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribL1ui64vARB, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttribL1ui64vNV)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribL2dv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribL2dvEXT, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttribL2i64vNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttribL2ui64vNV)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribL3dv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribL3dvEXT, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttribL3i64vNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttribL3ui64vNV)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribL4dv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribL4dvEXT, 0u, 8)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttribL4i64vNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttribL4ui64vNV)
UMESHU_WOW64_BINDING(wow64_ext_glVertexAttribLPointer, GL_ARRAY_BUFFER_BINDING, 20)
UMESHU_WOW64_BINDING(wow64_ext_glVertexAttribLPointerEXT, GL_ARRAY_BUFFER_BINDING, 20)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribP1uiv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribP2uiv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribP3uiv, 0u, 16)
UMESHU_WOW64_PTRS(wow64_ext_glVertexAttribP4uiv, 0u, 16)
UMESHU_WOW64_BINDING(wow64_ext_glVertexAttribPointer, GL_ARRAY_BUFFER_BINDING, 24)
UMESHU_WOW64_BINDING(wow64_ext_glVertexAttribPointerARB, GL_ARRAY_BUFFER_BINDING, 24)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttribPointerNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttribs1dvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttribs1fvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttribs1hvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttribs1svNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttribs2dvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttribs2fvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttribs2hvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttribs2svNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttribs3dvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttribs3fvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttribs3hvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttribs3svNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttribs4dvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttribs4fvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttribs4hvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttribs4svNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexAttribs4ubvNV)
UMESHU_WOW64_PTRS(wow64_ext_glVertexP2uiv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexP3uiv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glVertexP4uiv, 0u, 8)
UMESHU_WOW64_BINDING(wow64_ext_glVertexPointerEXT, GL_ARRAY_BUFFER_BINDING, 20)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexPointerListIBM)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexPointervINTEL)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexStream1dvATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexStream1fvATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexStream1ivATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexStream1svATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexStream2dvATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexStream2fvATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexStream2ivATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexStream2svATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexStream3dvATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexStream3fvATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexStream3ivATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexStream3svATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexStream4dvATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexStream4fvATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexStream4ivATI)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexStream4svATI)
UMESHU_WOW64_BINDING(wow64_ext_glVertexWeightPointerEXT, GL_ARRAY_BUFFER_BINDING, 16)
UMESHU_WOW64_PTRS(wow64_ext_glVertexWeightfvEXT, 0u, 4)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVertexWeighthvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVideoCaptureNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVideoCaptureStreamParameterdvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVideoCaptureStreamParameterfvNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_glVideoCaptureStreamParameterivNV)
UMESHU_WOW64_PTRS(wow64_ext_glViewportArrayv, 0u, 12)
UMESHU_WOW64_PTRS(wow64_ext_glViewportIndexedfv, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glWaitSemaphoreEXT, 0u, 12, 24, 20)
UMESHU_WOW64_UNADAPTED(wow64_ext_glWaitSemaphoreui64NVX)
UMESHU_WOW64_PTRS(wow64_ext_glWaitSync, 1u, 4)
UMESHU_WOW64_UNADAPTED(wow64_ext_glWeightPathsNV)
UMESHU_WOW64_BINDING(wow64_ext_glWeightPointerARB, GL_ARRAY_BUFFER_BINDING, 16)
UMESHU_WOW64_PTRS(wow64_ext_glWeightbvARB, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glWeightdvARB, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glWeightfvARB, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glWeightivARB, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glWeightsvARB, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glWeightubvARB, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glWeightuivARB, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glWeightusvARB, 0u, 8)
UMESHU_WOW64_PTRS(wow64_ext_glWindowPos2dv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glWindowPos2dvARB, 0u, 4)
UMESHU_WOW64_UNADAPTED(wow64_ext_glWindowPos2dvMESA)
UMESHU_WOW64_PTRS(wow64_ext_glWindowPos2fv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glWindowPos2fvARB, 0u, 4)
UMESHU_WOW64_UNADAPTED(wow64_ext_glWindowPos2fvMESA)
UMESHU_WOW64_PTRS(wow64_ext_glWindowPos2iv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glWindowPos2ivARB, 0u, 4)
UMESHU_WOW64_UNADAPTED(wow64_ext_glWindowPos2ivMESA)
UMESHU_WOW64_PTRS(wow64_ext_glWindowPos2sv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glWindowPos2svARB, 0u, 4)
UMESHU_WOW64_UNADAPTED(wow64_ext_glWindowPos2svMESA)
UMESHU_WOW64_PTRS(wow64_ext_glWindowPos3dv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glWindowPos3dvARB, 0u, 4)
UMESHU_WOW64_UNADAPTED(wow64_ext_glWindowPos3dvMESA)
UMESHU_WOW64_PTRS(wow64_ext_glWindowPos3fv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glWindowPos3fvARB, 0u, 4)
UMESHU_WOW64_UNADAPTED(wow64_ext_glWindowPos3fvMESA)
UMESHU_WOW64_PTRS(wow64_ext_glWindowPos3iv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glWindowPos3ivARB, 0u, 4)
UMESHU_WOW64_UNADAPTED(wow64_ext_glWindowPos3ivMESA)
UMESHU_WOW64_PTRS(wow64_ext_glWindowPos3sv, 0u, 4)
UMESHU_WOW64_PTRS(wow64_ext_glWindowPos3svARB, 0u, 4)
UMESHU_WOW64_UNADAPTED(wow64_ext_glWindowPos3svMESA)
UMESHU_WOW64_UNADAPTED(wow64_ext_glWindowPos4dvMESA)
UMESHU_WOW64_UNADAPTED(wow64_ext_glWindowPos4fvMESA)
UMESHU_WOW64_UNADAPTED(wow64_ext_glWindowPos4ivMESA)
UMESHU_WOW64_UNADAPTED(wow64_ext_glWindowPos4svMESA)
UMESHU_WOW64_PTRS(wow64_ext_glWindowRectanglesEXT, 0u, 12)
UMESHU_WOW64_UNADAPTED(wow64_ext_wglAllocateMemoryNV)
UMESHU_WOW64_UNADAPTED(wow64_ext_wglFreeMemoryNV)
UMESHU_WOW64_PTRS(wow64_ext_wglQueryCurrentRendererIntegerWINE, 0u, 8)

#define wow64_wgl_wglDeleteContext umeshu_wow64_wgl_wglDeleteContext
#define wow64_wgl_wglGetPixelFormat umeshu_wow64_wgl_wglGetPixelFormat
#define wow64_wgl_wglSetPixelFormat umeshu_wow64_wgl_wglSetPixelFormat
#define wow64_wgl_wglSwapBuffers umeshu_wow64_wgl_wglSwapBuffers
#define wow64_gl_glAreTexturesResident umeshu_wow64_gl_glAreTexturesResident
#define wow64_gl_glBitmap umeshu_wow64_gl_glBitmap
#define wow64_gl_glCallLists umeshu_wow64_gl_glCallLists
#define wow64_gl_glClipPlane umeshu_wow64_gl_glClipPlane
#define wow64_gl_glColor3bv umeshu_wow64_gl_glColor3bv
#define wow64_gl_glColor3dv umeshu_wow64_gl_glColor3dv
#define wow64_gl_glColor3fv umeshu_wow64_gl_glColor3fv
#define wow64_gl_glColor3iv umeshu_wow64_gl_glColor3iv
#define wow64_gl_glColor3sv umeshu_wow64_gl_glColor3sv
#define wow64_gl_glColor3ubv umeshu_wow64_gl_glColor3ubv
#define wow64_gl_glColor3uiv umeshu_wow64_gl_glColor3uiv
#define wow64_gl_glColor3usv umeshu_wow64_gl_glColor3usv
#define wow64_gl_glColor4bv umeshu_wow64_gl_glColor4bv
#define wow64_gl_glColor4dv umeshu_wow64_gl_glColor4dv
#define wow64_gl_glColor4fv umeshu_wow64_gl_glColor4fv
#define wow64_gl_glColor4iv umeshu_wow64_gl_glColor4iv
#define wow64_gl_glColor4sv umeshu_wow64_gl_glColor4sv
#define wow64_gl_glColor4ubv umeshu_wow64_gl_glColor4ubv
#define wow64_gl_glColor4uiv umeshu_wow64_gl_glColor4uiv
#define wow64_gl_glColor4usv umeshu_wow64_gl_glColor4usv
#define wow64_gl_glColorPointer umeshu_wow64_gl_glColorPointer
#define wow64_gl_glDeleteTextures umeshu_wow64_gl_glDeleteTextures
#define wow64_gl_glDrawElements umeshu_wow64_gl_glDrawElements
#define wow64_gl_glDrawPixels umeshu_wow64_gl_glDrawPixels
#define wow64_gl_glEdgeFlagPointer umeshu_wow64_gl_glEdgeFlagPointer
#define wow64_gl_glEdgeFlagv umeshu_wow64_gl_glEdgeFlagv
#define wow64_gl_glEvalCoord1dv umeshu_wow64_gl_glEvalCoord1dv
#define wow64_gl_glEvalCoord1fv umeshu_wow64_gl_glEvalCoord1fv
#define wow64_gl_glEvalCoord2dv umeshu_wow64_gl_glEvalCoord2dv
#define wow64_gl_glEvalCoord2fv umeshu_wow64_gl_glEvalCoord2fv
#define wow64_gl_glFeedbackBuffer umeshu_wow64_gl_glFeedbackBuffer
#define wow64_gl_glFogfv umeshu_wow64_gl_glFogfv
#define wow64_gl_glFogiv umeshu_wow64_gl_glFogiv
#define wow64_gl_glGenTextures umeshu_wow64_gl_glGenTextures
#define wow64_gl_glGetBooleanv umeshu_wow64_gl_glGetBooleanv
#define wow64_gl_glGetClipPlane umeshu_wow64_gl_glGetClipPlane
#define wow64_gl_glGetDoublev umeshu_wow64_gl_glGetDoublev
#define wow64_gl_glGetFloatv umeshu_wow64_gl_glGetFloatv
#define wow64_gl_glGetIntegerv umeshu_wow64_gl_glGetIntegerv
#define wow64_gl_glGetLightfv umeshu_wow64_gl_glGetLightfv
#define wow64_gl_glGetLightiv umeshu_wow64_gl_glGetLightiv
#define wow64_gl_glGetMapdv umeshu_wow64_gl_glGetMapdv
#define wow64_gl_glGetMapfv umeshu_wow64_gl_glGetMapfv
#define wow64_gl_glGetMapiv umeshu_wow64_gl_glGetMapiv
#define wow64_gl_glGetMaterialfv umeshu_wow64_gl_glGetMaterialfv
#define wow64_gl_glGetMaterialiv umeshu_wow64_gl_glGetMaterialiv
#define wow64_gl_glGetPixelMapfv umeshu_wow64_gl_glGetPixelMapfv
#define wow64_gl_glGetPixelMapuiv umeshu_wow64_gl_glGetPixelMapuiv
#define wow64_gl_glGetPixelMapusv umeshu_wow64_gl_glGetPixelMapusv
#define wow64_gl_glGetPointerv umeshu_wow64_gl_glGetPointerv
#define wow64_gl_glGetPolygonStipple umeshu_wow64_gl_glGetPolygonStipple
#define wow64_gl_glGetString umeshu_wow64_gl_glGetString
#define wow64_gl_glGetTexEnvfv umeshu_wow64_gl_glGetTexEnvfv
#define wow64_gl_glGetTexEnviv umeshu_wow64_gl_glGetTexEnviv
#define wow64_gl_glGetTexGendv umeshu_wow64_gl_glGetTexGendv
#define wow64_gl_glGetTexGenfv umeshu_wow64_gl_glGetTexGenfv
#define wow64_gl_glGetTexGeniv umeshu_wow64_gl_glGetTexGeniv
#define wow64_gl_glGetTexImage umeshu_wow64_gl_glGetTexImage
#define wow64_gl_glGetTexLevelParameterfv umeshu_wow64_gl_glGetTexLevelParameterfv
#define wow64_gl_glGetTexLevelParameteriv umeshu_wow64_gl_glGetTexLevelParameteriv
#define wow64_gl_glGetTexParameterfv umeshu_wow64_gl_glGetTexParameterfv
#define wow64_gl_glGetTexParameteriv umeshu_wow64_gl_glGetTexParameteriv
#define wow64_gl_glIndexPointer umeshu_wow64_gl_glIndexPointer
#define wow64_gl_glIndexdv umeshu_wow64_gl_glIndexdv
#define wow64_gl_glIndexfv umeshu_wow64_gl_glIndexfv
#define wow64_gl_glIndexiv umeshu_wow64_gl_glIndexiv
#define wow64_gl_glIndexsv umeshu_wow64_gl_glIndexsv
#define wow64_gl_glIndexubv umeshu_wow64_gl_glIndexubv
#define wow64_gl_glInterleavedArrays umeshu_wow64_gl_glInterleavedArrays
#define wow64_gl_glLightModelfv umeshu_wow64_gl_glLightModelfv
#define wow64_gl_glLightModeliv umeshu_wow64_gl_glLightModeliv
#define wow64_gl_glLightfv umeshu_wow64_gl_glLightfv
#define wow64_gl_glLightiv umeshu_wow64_gl_glLightiv
#define wow64_gl_glLoadMatrixd umeshu_wow64_gl_glLoadMatrixd
#define wow64_gl_glLoadMatrixf umeshu_wow64_gl_glLoadMatrixf
#define wow64_gl_glMap1d umeshu_wow64_gl_glMap1d
#define wow64_gl_glMap1f umeshu_wow64_gl_glMap1f
#define wow64_gl_glMap2d umeshu_wow64_gl_glMap2d
#define wow64_gl_glMap2f umeshu_wow64_gl_glMap2f
#define wow64_gl_glMaterialfv umeshu_wow64_gl_glMaterialfv
#define wow64_gl_glMaterialiv umeshu_wow64_gl_glMaterialiv
#define wow64_gl_glMultMatrixd umeshu_wow64_gl_glMultMatrixd
#define wow64_gl_glMultMatrixf umeshu_wow64_gl_glMultMatrixf
#define wow64_gl_glNormal3bv umeshu_wow64_gl_glNormal3bv
#define wow64_gl_glNormal3dv umeshu_wow64_gl_glNormal3dv
#define wow64_gl_glNormal3fv umeshu_wow64_gl_glNormal3fv
#define wow64_gl_glNormal3iv umeshu_wow64_gl_glNormal3iv
#define wow64_gl_glNormal3sv umeshu_wow64_gl_glNormal3sv
#define wow64_gl_glNormalPointer umeshu_wow64_gl_glNormalPointer
#define wow64_gl_glPixelMapfv umeshu_wow64_gl_glPixelMapfv
#define wow64_gl_glPixelMapuiv umeshu_wow64_gl_glPixelMapuiv
#define wow64_gl_glPixelMapusv umeshu_wow64_gl_glPixelMapusv
#define wow64_gl_glPolygonStipple umeshu_wow64_gl_glPolygonStipple
#define wow64_gl_glPrioritizeTextures umeshu_wow64_gl_glPrioritizeTextures
#define wow64_gl_glRasterPos2dv umeshu_wow64_gl_glRasterPos2dv
#define wow64_gl_glRasterPos2fv umeshu_wow64_gl_glRasterPos2fv
#define wow64_gl_glRasterPos2iv umeshu_wow64_gl_glRasterPos2iv
#define wow64_gl_glRasterPos2sv umeshu_wow64_gl_glRasterPos2sv
#define wow64_gl_glRasterPos3dv umeshu_wow64_gl_glRasterPos3dv
#define wow64_gl_glRasterPos3fv umeshu_wow64_gl_glRasterPos3fv
#define wow64_gl_glRasterPos3iv umeshu_wow64_gl_glRasterPos3iv
#define wow64_gl_glRasterPos3sv umeshu_wow64_gl_glRasterPos3sv
#define wow64_gl_glRasterPos4dv umeshu_wow64_gl_glRasterPos4dv
#define wow64_gl_glRasterPos4fv umeshu_wow64_gl_glRasterPos4fv
#define wow64_gl_glRasterPos4iv umeshu_wow64_gl_glRasterPos4iv
#define wow64_gl_glRasterPos4sv umeshu_wow64_gl_glRasterPos4sv
#define wow64_gl_glReadPixels umeshu_wow64_gl_glReadPixels
#define wow64_gl_glRectdv umeshu_wow64_gl_glRectdv
#define wow64_gl_glRectfv umeshu_wow64_gl_glRectfv
#define wow64_gl_glRectiv umeshu_wow64_gl_glRectiv
#define wow64_gl_glRectsv umeshu_wow64_gl_glRectsv
#define wow64_gl_glSelectBuffer umeshu_wow64_gl_glSelectBuffer
#define wow64_gl_glTexCoord1dv umeshu_wow64_gl_glTexCoord1dv
#define wow64_gl_glTexCoord1fv umeshu_wow64_gl_glTexCoord1fv
#define wow64_gl_glTexCoord1iv umeshu_wow64_gl_glTexCoord1iv
#define wow64_gl_glTexCoord1sv umeshu_wow64_gl_glTexCoord1sv
#define wow64_gl_glTexCoord2dv umeshu_wow64_gl_glTexCoord2dv
#define wow64_gl_glTexCoord2fv umeshu_wow64_gl_glTexCoord2fv
#define wow64_gl_glTexCoord2iv umeshu_wow64_gl_glTexCoord2iv
#define wow64_gl_glTexCoord2sv umeshu_wow64_gl_glTexCoord2sv
#define wow64_gl_glTexCoord3dv umeshu_wow64_gl_glTexCoord3dv
#define wow64_gl_glTexCoord3fv umeshu_wow64_gl_glTexCoord3fv
#define wow64_gl_glTexCoord3iv umeshu_wow64_gl_glTexCoord3iv
#define wow64_gl_glTexCoord3sv umeshu_wow64_gl_glTexCoord3sv
#define wow64_gl_glTexCoord4dv umeshu_wow64_gl_glTexCoord4dv
#define wow64_gl_glTexCoord4fv umeshu_wow64_gl_glTexCoord4fv
#define wow64_gl_glTexCoord4iv umeshu_wow64_gl_glTexCoord4iv
#define wow64_gl_glTexCoord4sv umeshu_wow64_gl_glTexCoord4sv
#define wow64_gl_glTexCoordPointer umeshu_wow64_gl_glTexCoordPointer
#define wow64_gl_glTexEnvfv umeshu_wow64_gl_glTexEnvfv
#define wow64_gl_glTexEnviv umeshu_wow64_gl_glTexEnviv
#define wow64_gl_glTexGendv umeshu_wow64_gl_glTexGendv
#define wow64_gl_glTexGenfv umeshu_wow64_gl_glTexGenfv
#define wow64_gl_glTexGeniv umeshu_wow64_gl_glTexGeniv
#define wow64_gl_glTexImage1D umeshu_wow64_gl_glTexImage1D
#define wow64_gl_glTexImage2D umeshu_wow64_gl_glTexImage2D
#define wow64_gl_glTexParameterfv umeshu_wow64_gl_glTexParameterfv
#define wow64_gl_glTexParameteriv umeshu_wow64_gl_glTexParameteriv
#define wow64_gl_glTexSubImage1D umeshu_wow64_gl_glTexSubImage1D
#define wow64_gl_glTexSubImage2D umeshu_wow64_gl_glTexSubImage2D
#define wow64_gl_glVertex2dv umeshu_wow64_gl_glVertex2dv
#define wow64_gl_glVertex2fv umeshu_wow64_gl_glVertex2fv
#define wow64_gl_glVertex2iv umeshu_wow64_gl_glVertex2iv
#define wow64_gl_glVertex2sv umeshu_wow64_gl_glVertex2sv
#define wow64_gl_glVertex3dv umeshu_wow64_gl_glVertex3dv
#define wow64_gl_glVertex3fv umeshu_wow64_gl_glVertex3fv
#define wow64_gl_glVertex3iv umeshu_wow64_gl_glVertex3iv
#define wow64_gl_glVertex3sv umeshu_wow64_gl_glVertex3sv
#define wow64_gl_glVertex4dv umeshu_wow64_gl_glVertex4dv
#define wow64_gl_glVertex4fv umeshu_wow64_gl_glVertex4fv
#define wow64_gl_glVertex4iv umeshu_wow64_gl_glVertex4iv
#define wow64_gl_glVertex4sv umeshu_wow64_gl_glVertex4sv
#define wow64_gl_glVertexPointer umeshu_wow64_gl_glVertexPointer
#define wow64_ext_glActiveVaryingNV umeshu_wow64_ext_glActiveVaryingNV
#define wow64_ext_glAreProgramsResidentNV umeshu_wow64_ext_glAreProgramsResidentNV
#define wow64_ext_glAreTexturesResidentEXT umeshu_wow64_ext_glAreTexturesResidentEXT
#define wow64_ext_glAsyncCopyBufferSubDataNVX umeshu_wow64_ext_glAsyncCopyBufferSubDataNVX
#define wow64_ext_glAsyncCopyImageSubDataNVX umeshu_wow64_ext_glAsyncCopyImageSubDataNVX
#define wow64_ext_glBindAttribLocation umeshu_wow64_ext_glBindAttribLocation
#define wow64_ext_glBindAttribLocationARB umeshu_wow64_ext_glBindAttribLocationARB
#define wow64_ext_glBindBuffersBase umeshu_wow64_ext_glBindBuffersBase
#define wow64_ext_glBindBuffersRange umeshu_wow64_ext_glBindBuffersRange
#define wow64_ext_glBindFragDataLocation umeshu_wow64_ext_glBindFragDataLocation
#define wow64_ext_glBindFragDataLocationEXT umeshu_wow64_ext_glBindFragDataLocationEXT
#define wow64_ext_glBindFragDataLocationIndexed umeshu_wow64_ext_glBindFragDataLocationIndexed
#define wow64_ext_glBindImageTextures umeshu_wow64_ext_glBindImageTextures
#define wow64_ext_glBindSamplers umeshu_wow64_ext_glBindSamplers
#define wow64_ext_glBindTextures umeshu_wow64_ext_glBindTextures
#define wow64_ext_glBindVertexBuffers umeshu_wow64_ext_glBindVertexBuffers
#define wow64_ext_glBinormal3bvEXT umeshu_wow64_ext_glBinormal3bvEXT
#define wow64_ext_glBinormal3dvEXT umeshu_wow64_ext_glBinormal3dvEXT
#define wow64_ext_glBinormal3fvEXT umeshu_wow64_ext_glBinormal3fvEXT
#define wow64_ext_glBinormal3ivEXT umeshu_wow64_ext_glBinormal3ivEXT
#define wow64_ext_glBinormal3svEXT umeshu_wow64_ext_glBinormal3svEXT
#define wow64_ext_glBinormalPointerEXT umeshu_wow64_ext_glBinormalPointerEXT
#define wow64_ext_glBitmapxOES umeshu_wow64_ext_glBitmapxOES
#define wow64_ext_glBufferData umeshu_wow64_ext_glBufferData
#define wow64_ext_glBufferDataARB umeshu_wow64_ext_glBufferDataARB
#define wow64_ext_glBufferStorage umeshu_wow64_ext_glBufferStorage
#define wow64_ext_glBufferSubData umeshu_wow64_ext_glBufferSubData
#define wow64_ext_glBufferSubDataARB umeshu_wow64_ext_glBufferSubDataARB
#define wow64_ext_glClearBufferData umeshu_wow64_ext_glClearBufferData
#define wow64_ext_glClearBufferSubData umeshu_wow64_ext_glClearBufferSubData
#define wow64_ext_glClearBufferfv umeshu_wow64_ext_glClearBufferfv
#define wow64_ext_glClearBufferiv umeshu_wow64_ext_glClearBufferiv
#define wow64_ext_glClearBufferuiv umeshu_wow64_ext_glClearBufferuiv
#define wow64_ext_glClearNamedBufferData umeshu_wow64_ext_glClearNamedBufferData
#define wow64_ext_glClearNamedBufferDataEXT umeshu_wow64_ext_glClearNamedBufferDataEXT
#define wow64_ext_glClearNamedBufferSubData umeshu_wow64_ext_glClearNamedBufferSubData
#define wow64_ext_glClearNamedBufferSubDataEXT umeshu_wow64_ext_glClearNamedBufferSubDataEXT
#define wow64_ext_glClearNamedFramebufferfv umeshu_wow64_ext_glClearNamedFramebufferfv
#define wow64_ext_glClearNamedFramebufferiv umeshu_wow64_ext_glClearNamedFramebufferiv
#define wow64_ext_glClearNamedFramebufferuiv umeshu_wow64_ext_glClearNamedFramebufferuiv
#define wow64_ext_glClearTexImage umeshu_wow64_ext_glClearTexImage
#define wow64_ext_glClearTexSubImage umeshu_wow64_ext_glClearTexSubImage
#define wow64_ext_glClientWaitSemaphoreui64NVX umeshu_wow64_ext_glClientWaitSemaphoreui64NVX
#define wow64_ext_glClientWaitSync umeshu_wow64_ext_glClientWaitSync
#define wow64_ext_glClipPlanef umeshu_wow64_ext_glClipPlanef
#define wow64_ext_glClipPlanefOES umeshu_wow64_ext_glClipPlanefOES
#define wow64_ext_glClipPlanex umeshu_wow64_ext_glClipPlanex
#define wow64_ext_glClipPlanexOES umeshu_wow64_ext_glClipPlanexOES
#define wow64_ext_glColor3fVertex3fvSUN umeshu_wow64_ext_glColor3fVertex3fvSUN
#define wow64_ext_glColor3hvNV umeshu_wow64_ext_glColor3hvNV
#define wow64_ext_glColor3xvOES umeshu_wow64_ext_glColor3xvOES
#define wow64_ext_glColor4fNormal3fVertex3fvSUN umeshu_wow64_ext_glColor4fNormal3fVertex3fvSUN
#define wow64_ext_glColor4hvNV umeshu_wow64_ext_glColor4hvNV
#define wow64_ext_glColor4ubVertex2fvSUN umeshu_wow64_ext_glColor4ubVertex2fvSUN
#define wow64_ext_glColor4ubVertex3fvSUN umeshu_wow64_ext_glColor4ubVertex3fvSUN
#define wow64_ext_glColor4xvOES umeshu_wow64_ext_glColor4xvOES
#define wow64_ext_glColorP3uiv umeshu_wow64_ext_glColorP3uiv
#define wow64_ext_glColorP4uiv umeshu_wow64_ext_glColorP4uiv
#define wow64_ext_glColorPointerEXT umeshu_wow64_ext_glColorPointerEXT
#define wow64_ext_glColorPointerListIBM umeshu_wow64_ext_glColorPointerListIBM
#define wow64_ext_glColorPointervINTEL umeshu_wow64_ext_glColorPointervINTEL
#define wow64_ext_glColorSubTable umeshu_wow64_ext_glColorSubTable
#define wow64_ext_glColorSubTableEXT umeshu_wow64_ext_glColorSubTableEXT
#define wow64_ext_glColorTable umeshu_wow64_ext_glColorTable
#define wow64_ext_glColorTableEXT umeshu_wow64_ext_glColorTableEXT
#define wow64_ext_glColorTableParameterfv umeshu_wow64_ext_glColorTableParameterfv
#define wow64_ext_glColorTableParameterfvSGI umeshu_wow64_ext_glColorTableParameterfvSGI
#define wow64_ext_glColorTableParameteriv umeshu_wow64_ext_glColorTableParameteriv
#define wow64_ext_glColorTableParameterivSGI umeshu_wow64_ext_glColorTableParameterivSGI
#define wow64_ext_glColorTableSGI umeshu_wow64_ext_glColorTableSGI
#define wow64_ext_glCombinerParameterfvNV umeshu_wow64_ext_glCombinerParameterfvNV
#define wow64_ext_glCombinerParameterivNV umeshu_wow64_ext_glCombinerParameterivNV
#define wow64_ext_glCombinerStageParameterfvNV umeshu_wow64_ext_glCombinerStageParameterfvNV
#define wow64_ext_glCompileShaderIncludeARB umeshu_wow64_ext_glCompileShaderIncludeARB
#define wow64_ext_glCompressedMultiTexImage1DEXT umeshu_wow64_ext_glCompressedMultiTexImage1DEXT
#define wow64_ext_glCompressedMultiTexImage2DEXT umeshu_wow64_ext_glCompressedMultiTexImage2DEXT
#define wow64_ext_glCompressedMultiTexImage3DEXT umeshu_wow64_ext_glCompressedMultiTexImage3DEXT
#define wow64_ext_glCompressedMultiTexSubImage1DEXT umeshu_wow64_ext_glCompressedMultiTexSubImage1DEXT
#define wow64_ext_glCompressedMultiTexSubImage2DEXT umeshu_wow64_ext_glCompressedMultiTexSubImage2DEXT
#define wow64_ext_glCompressedMultiTexSubImage3DEXT umeshu_wow64_ext_glCompressedMultiTexSubImage3DEXT
#define wow64_ext_glCompressedTexImage1D umeshu_wow64_ext_glCompressedTexImage1D
#define wow64_ext_glCompressedTexImage1DARB umeshu_wow64_ext_glCompressedTexImage1DARB
#define wow64_ext_glCompressedTexImage2D umeshu_wow64_ext_glCompressedTexImage2D
#define wow64_ext_glCompressedTexImage2DARB umeshu_wow64_ext_glCompressedTexImage2DARB
#define wow64_ext_glCompressedTexImage3D umeshu_wow64_ext_glCompressedTexImage3D
#define wow64_ext_glCompressedTexImage3DARB umeshu_wow64_ext_glCompressedTexImage3DARB
#define wow64_ext_glCompressedTexSubImage1D umeshu_wow64_ext_glCompressedTexSubImage1D
#define wow64_ext_glCompressedTexSubImage1DARB umeshu_wow64_ext_glCompressedTexSubImage1DARB
#define wow64_ext_glCompressedTexSubImage2D umeshu_wow64_ext_glCompressedTexSubImage2D
#define wow64_ext_glCompressedTexSubImage2DARB umeshu_wow64_ext_glCompressedTexSubImage2DARB
#define wow64_ext_glCompressedTexSubImage3D umeshu_wow64_ext_glCompressedTexSubImage3D
#define wow64_ext_glCompressedTexSubImage3DARB umeshu_wow64_ext_glCompressedTexSubImage3DARB
#define wow64_ext_glCompressedTextureImage1DEXT umeshu_wow64_ext_glCompressedTextureImage1DEXT
#define wow64_ext_glCompressedTextureImage2DEXT umeshu_wow64_ext_glCompressedTextureImage2DEXT
#define wow64_ext_glCompressedTextureImage3DEXT umeshu_wow64_ext_glCompressedTextureImage3DEXT
#define wow64_ext_glCompressedTextureSubImage1D umeshu_wow64_ext_glCompressedTextureSubImage1D
#define wow64_ext_glCompressedTextureSubImage1DEXT umeshu_wow64_ext_glCompressedTextureSubImage1DEXT
#define wow64_ext_glCompressedTextureSubImage2D umeshu_wow64_ext_glCompressedTextureSubImage2D
#define wow64_ext_glCompressedTextureSubImage2DEXT umeshu_wow64_ext_glCompressedTextureSubImage2DEXT
#define wow64_ext_glCompressedTextureSubImage3D umeshu_wow64_ext_glCompressedTextureSubImage3D
#define wow64_ext_glCompressedTextureSubImage3DEXT umeshu_wow64_ext_glCompressedTextureSubImage3DEXT
#define wow64_ext_glConvolutionFilter1D umeshu_wow64_ext_glConvolutionFilter1D
#define wow64_ext_glConvolutionFilter1DEXT umeshu_wow64_ext_glConvolutionFilter1DEXT
#define wow64_ext_glConvolutionFilter2D umeshu_wow64_ext_glConvolutionFilter2D
#define wow64_ext_glConvolutionFilter2DEXT umeshu_wow64_ext_glConvolutionFilter2DEXT
#define wow64_ext_glConvolutionParameterfv umeshu_wow64_ext_glConvolutionParameterfv
#define wow64_ext_glConvolutionParameterfvEXT umeshu_wow64_ext_glConvolutionParameterfvEXT
#define wow64_ext_glConvolutionParameteriv umeshu_wow64_ext_glConvolutionParameteriv
#define wow64_ext_glConvolutionParameterivEXT umeshu_wow64_ext_glConvolutionParameterivEXT
#define wow64_ext_glConvolutionParameterxvOES umeshu_wow64_ext_glConvolutionParameterxvOES
#define wow64_ext_glCoverFillPathInstancedNV umeshu_wow64_ext_glCoverFillPathInstancedNV
#define wow64_ext_glCoverStrokePathInstancedNV umeshu_wow64_ext_glCoverStrokePathInstancedNV
#define wow64_ext_glCoverageModulationTableNV umeshu_wow64_ext_glCoverageModulationTableNV
#define wow64_ext_glCreateBuffers umeshu_wow64_ext_glCreateBuffers
#define wow64_ext_glCreateCommandListsNV umeshu_wow64_ext_glCreateCommandListsNV
#define wow64_ext_glCreateFramebuffers umeshu_wow64_ext_glCreateFramebuffers
#define wow64_ext_glCreateMemoryObjectsEXT umeshu_wow64_ext_glCreateMemoryObjectsEXT
#define wow64_ext_glCreatePerfQueryINTEL umeshu_wow64_ext_glCreatePerfQueryINTEL
#define wow64_ext_glCreateProgramPipelines umeshu_wow64_ext_glCreateProgramPipelines
#define wow64_ext_glCreateQueries umeshu_wow64_ext_glCreateQueries
#define wow64_ext_glCreateRenderbuffers umeshu_wow64_ext_glCreateRenderbuffers
#define wow64_ext_glCreateSamplers umeshu_wow64_ext_glCreateSamplers
#define wow64_ext_glCreateSemaphoresNV umeshu_wow64_ext_glCreateSemaphoresNV
#define wow64_ext_glCreateShaderProgramEXT umeshu_wow64_ext_glCreateShaderProgramEXT
#define wow64_ext_glCreateShaderProgramv umeshu_wow64_ext_glCreateShaderProgramv
#define wow64_ext_glCreateStatesNV umeshu_wow64_ext_glCreateStatesNV
#define wow64_ext_glCreateSyncFromCLeventARB umeshu_wow64_ext_glCreateSyncFromCLeventARB
#define wow64_ext_glCreateTextures umeshu_wow64_ext_glCreateTextures
#define wow64_ext_glCreateTransformFeedbacks umeshu_wow64_ext_glCreateTransformFeedbacks
#define wow64_ext_glCreateVertexArrays umeshu_wow64_ext_glCreateVertexArrays
#define wow64_ext_glCullParameterdvEXT umeshu_wow64_ext_glCullParameterdvEXT
#define wow64_ext_glCullParameterfvEXT umeshu_wow64_ext_glCullParameterfvEXT
#define wow64_ext_glDebugMessageCallback umeshu_wow64_ext_glDebugMessageCallback
#define wow64_ext_glDebugMessageCallbackAMD umeshu_wow64_ext_glDebugMessageCallbackAMD
#define wow64_ext_glDebugMessageCallbackARB umeshu_wow64_ext_glDebugMessageCallbackARB
#define wow64_ext_glDebugMessageControl umeshu_wow64_ext_glDebugMessageControl
#define wow64_ext_glDebugMessageControlARB umeshu_wow64_ext_glDebugMessageControlARB
#define wow64_ext_glDebugMessageEnableAMD umeshu_wow64_ext_glDebugMessageEnableAMD
#define wow64_ext_glDebugMessageInsert umeshu_wow64_ext_glDebugMessageInsert
#define wow64_ext_glDebugMessageInsertAMD umeshu_wow64_ext_glDebugMessageInsertAMD
#define wow64_ext_glDebugMessageInsertARB umeshu_wow64_ext_glDebugMessageInsertARB
#define wow64_ext_glDeformationMap3dSGIX umeshu_wow64_ext_glDeformationMap3dSGIX
#define wow64_ext_glDeformationMap3fSGIX umeshu_wow64_ext_glDeformationMap3fSGIX
#define wow64_ext_glDeleteBuffers umeshu_wow64_ext_glDeleteBuffers
#define wow64_ext_glDeleteBuffersARB umeshu_wow64_ext_glDeleteBuffersARB
#define wow64_ext_glDeleteCommandListsNV umeshu_wow64_ext_glDeleteCommandListsNV
#define wow64_ext_glDeleteFencesAPPLE umeshu_wow64_ext_glDeleteFencesAPPLE
#define wow64_ext_glDeleteFencesNV umeshu_wow64_ext_glDeleteFencesNV
#define wow64_ext_glDeleteFramebuffers umeshu_wow64_ext_glDeleteFramebuffers
#define wow64_ext_glDeleteFramebuffersEXT umeshu_wow64_ext_glDeleteFramebuffersEXT
#define wow64_ext_glDeleteMemoryObjectsEXT umeshu_wow64_ext_glDeleteMemoryObjectsEXT
#define wow64_ext_glDeleteNamedStringARB umeshu_wow64_ext_glDeleteNamedStringARB
#define wow64_ext_glDeleteNamesAMD umeshu_wow64_ext_glDeleteNamesAMD
#define wow64_ext_glDeleteOcclusionQueriesNV umeshu_wow64_ext_glDeleteOcclusionQueriesNV
#define wow64_ext_glDeletePerfMonitorsAMD umeshu_wow64_ext_glDeletePerfMonitorsAMD
#define wow64_ext_glDeleteProgramPipelines umeshu_wow64_ext_glDeleteProgramPipelines
#define wow64_ext_glDeleteProgramsARB umeshu_wow64_ext_glDeleteProgramsARB
#define wow64_ext_glDeleteProgramsNV umeshu_wow64_ext_glDeleteProgramsNV
#define wow64_ext_glDeleteQueries umeshu_wow64_ext_glDeleteQueries
#define wow64_ext_glDeleteQueriesARB umeshu_wow64_ext_glDeleteQueriesARB
#define wow64_ext_glDeleteQueryResourceTagNV umeshu_wow64_ext_glDeleteQueryResourceTagNV
#define wow64_ext_glDeleteRenderbuffers umeshu_wow64_ext_glDeleteRenderbuffers
#define wow64_ext_glDeleteRenderbuffersEXT umeshu_wow64_ext_glDeleteRenderbuffersEXT
#define wow64_ext_glDeleteSamplers umeshu_wow64_ext_glDeleteSamplers
#define wow64_ext_glDeleteSemaphoresEXT umeshu_wow64_ext_glDeleteSemaphoresEXT
#define wow64_ext_glDeleteStatesNV umeshu_wow64_ext_glDeleteStatesNV
#define wow64_ext_glDeleteSync umeshu_wow64_ext_glDeleteSync
#define wow64_ext_glDeleteTexturesEXT umeshu_wow64_ext_glDeleteTexturesEXT
#define wow64_ext_glDeleteTransformFeedbacks umeshu_wow64_ext_glDeleteTransformFeedbacks
#define wow64_ext_glDeleteTransformFeedbacksNV umeshu_wow64_ext_glDeleteTransformFeedbacksNV
#define wow64_ext_glDeleteVertexArrays umeshu_wow64_ext_glDeleteVertexArrays
#define wow64_ext_glDeleteVertexArraysAPPLE umeshu_wow64_ext_glDeleteVertexArraysAPPLE
#define wow64_ext_glDepthRangeArraydvNV umeshu_wow64_ext_glDepthRangeArraydvNV
#define wow64_ext_glDepthRangeArrayv umeshu_wow64_ext_glDepthRangeArrayv
#define wow64_ext_glDetailTexFuncSGIS umeshu_wow64_ext_glDetailTexFuncSGIS
#define wow64_ext_glDrawArraysIndirect umeshu_wow64_ext_glDrawArraysIndirect
#define wow64_ext_glDrawBuffers umeshu_wow64_ext_glDrawBuffers
#define wow64_ext_glDrawBuffersARB umeshu_wow64_ext_glDrawBuffersARB
#define wow64_ext_glDrawBuffersATI umeshu_wow64_ext_glDrawBuffersATI
#define wow64_ext_glDrawCommandsAddressNV umeshu_wow64_ext_glDrawCommandsAddressNV
#define wow64_ext_glDrawCommandsNV umeshu_wow64_ext_glDrawCommandsNV
#define wow64_ext_glDrawCommandsStatesAddressNV umeshu_wow64_ext_glDrawCommandsStatesAddressNV
#define wow64_ext_glDrawCommandsStatesNV umeshu_wow64_ext_glDrawCommandsStatesNV
#define wow64_ext_glDrawElementsBaseVertex umeshu_wow64_ext_glDrawElementsBaseVertex
#define wow64_ext_glDrawElementsIndirect umeshu_wow64_ext_glDrawElementsIndirect
#define wow64_ext_glDrawElementsInstanced umeshu_wow64_ext_glDrawElementsInstanced
#define wow64_ext_glDrawElementsInstancedARB umeshu_wow64_ext_glDrawElementsInstancedARB
#define wow64_ext_glDrawElementsInstancedBaseInstance umeshu_wow64_ext_glDrawElementsInstancedBaseInstance
#define wow64_ext_glDrawElementsInstancedBaseVertex umeshu_wow64_ext_glDrawElementsInstancedBaseVertex
#define wow64_ext_glDrawElementsInstancedBaseVertexBaseInstance umeshu_wow64_ext_glDrawElementsInstancedBaseVertexBaseInstance
#define wow64_ext_glDrawElementsInstancedEXT umeshu_wow64_ext_glDrawElementsInstancedEXT
#define wow64_ext_glDrawRangeElements umeshu_wow64_ext_glDrawRangeElements
#define wow64_ext_glDrawRangeElementsBaseVertex umeshu_wow64_ext_glDrawRangeElementsBaseVertex
#define wow64_ext_glDrawRangeElementsEXT umeshu_wow64_ext_glDrawRangeElementsEXT
#define wow64_ext_glEGLImageTargetTexStorageEXT umeshu_wow64_ext_glEGLImageTargetTexStorageEXT
#define wow64_ext_glEGLImageTargetTextureStorageEXT umeshu_wow64_ext_glEGLImageTargetTextureStorageEXT
#define wow64_ext_glEdgeFlagPointerEXT umeshu_wow64_ext_glEdgeFlagPointerEXT
#define wow64_ext_glEdgeFlagPointerListIBM umeshu_wow64_ext_glEdgeFlagPointerListIBM
#define wow64_ext_glElementPointerAPPLE umeshu_wow64_ext_glElementPointerAPPLE
#define wow64_ext_glElementPointerATI umeshu_wow64_ext_glElementPointerATI
#define wow64_ext_glEvalCoord1xvOES umeshu_wow64_ext_glEvalCoord1xvOES
#define wow64_ext_glEvalCoord2xvOES umeshu_wow64_ext_glEvalCoord2xvOES
#define wow64_ext_glExecuteProgramNV umeshu_wow64_ext_glExecuteProgramNV
#define wow64_ext_glFeedbackBufferxOES umeshu_wow64_ext_glFeedbackBufferxOES
#define wow64_ext_glFenceSync umeshu_wow64_ext_glFenceSync
#define wow64_ext_glFinishAsyncSGIX umeshu_wow64_ext_glFinishAsyncSGIX
#define wow64_ext_glFlushVertexArrayRangeAPPLE umeshu_wow64_ext_glFlushVertexArrayRangeAPPLE
#define wow64_ext_glFogCoordPointer umeshu_wow64_ext_glFogCoordPointer
#define wow64_ext_glFogCoordPointerEXT umeshu_wow64_ext_glFogCoordPointerEXT
#define wow64_ext_glFogCoordPointerListIBM umeshu_wow64_ext_glFogCoordPointerListIBM
#define wow64_ext_glFogCoorddv umeshu_wow64_ext_glFogCoorddv
#define wow64_ext_glFogCoorddvEXT umeshu_wow64_ext_glFogCoorddvEXT
#define wow64_ext_glFogCoordfv umeshu_wow64_ext_glFogCoordfv
#define wow64_ext_glFogCoordfvEXT umeshu_wow64_ext_glFogCoordfvEXT
#define wow64_ext_glFogCoordhvNV umeshu_wow64_ext_glFogCoordhvNV
#define wow64_ext_glFogFuncSGIS umeshu_wow64_ext_glFogFuncSGIS
#define wow64_ext_glFogxv umeshu_wow64_ext_glFogxv
#define wow64_ext_glFogxvOES umeshu_wow64_ext_glFogxvOES
#define wow64_ext_glFragmentLightModelfvSGIX umeshu_wow64_ext_glFragmentLightModelfvSGIX
#define wow64_ext_glFragmentLightModelivSGIX umeshu_wow64_ext_glFragmentLightModelivSGIX
#define wow64_ext_glFragmentLightfvSGIX umeshu_wow64_ext_glFragmentLightfvSGIX
#define wow64_ext_glFragmentLightivSGIX umeshu_wow64_ext_glFragmentLightivSGIX
#define wow64_ext_glFragmentMaterialfvSGIX umeshu_wow64_ext_glFragmentMaterialfvSGIX
#define wow64_ext_glFragmentMaterialivSGIX umeshu_wow64_ext_glFragmentMaterialivSGIX
#define wow64_ext_glFramebufferDrawBuffersEXT umeshu_wow64_ext_glFramebufferDrawBuffersEXT
#define wow64_ext_glFramebufferSampleLocationsfvARB umeshu_wow64_ext_glFramebufferSampleLocationsfvARB
#define wow64_ext_glFramebufferSampleLocationsfvNV umeshu_wow64_ext_glFramebufferSampleLocationsfvNV
#define wow64_ext_glFramebufferSamplePositionsfvAMD umeshu_wow64_ext_glFramebufferSamplePositionsfvAMD
#define wow64_ext_glGenBuffers umeshu_wow64_ext_glGenBuffers
#define wow64_ext_glGenBuffersARB umeshu_wow64_ext_glGenBuffersARB
#define wow64_ext_glGenFencesAPPLE umeshu_wow64_ext_glGenFencesAPPLE
#define wow64_ext_glGenFencesNV umeshu_wow64_ext_glGenFencesNV
#define wow64_ext_glGenFramebuffers umeshu_wow64_ext_glGenFramebuffers
#define wow64_ext_glGenFramebuffersEXT umeshu_wow64_ext_glGenFramebuffersEXT
#define wow64_ext_glGenNamesAMD umeshu_wow64_ext_glGenNamesAMD
#define wow64_ext_glGenOcclusionQueriesNV umeshu_wow64_ext_glGenOcclusionQueriesNV
#define wow64_ext_glGenPerfMonitorsAMD umeshu_wow64_ext_glGenPerfMonitorsAMD
#define wow64_ext_glGenProgramPipelines umeshu_wow64_ext_glGenProgramPipelines
#define wow64_ext_glGenProgramsARB umeshu_wow64_ext_glGenProgramsARB
#define wow64_ext_glGenProgramsNV umeshu_wow64_ext_glGenProgramsNV
#define wow64_ext_glGenQueries umeshu_wow64_ext_glGenQueries
#define wow64_ext_glGenQueriesARB umeshu_wow64_ext_glGenQueriesARB
#define wow64_ext_glGenQueryResourceTagNV umeshu_wow64_ext_glGenQueryResourceTagNV
#define wow64_ext_glGenRenderbuffers umeshu_wow64_ext_glGenRenderbuffers
#define wow64_ext_glGenRenderbuffersEXT umeshu_wow64_ext_glGenRenderbuffersEXT
#define wow64_ext_glGenSamplers umeshu_wow64_ext_glGenSamplers
#define wow64_ext_glGenSemaphoresEXT umeshu_wow64_ext_glGenSemaphoresEXT
#define wow64_ext_glGenTexturesEXT umeshu_wow64_ext_glGenTexturesEXT
#define wow64_ext_glGenTransformFeedbacks umeshu_wow64_ext_glGenTransformFeedbacks
#define wow64_ext_glGenTransformFeedbacksNV umeshu_wow64_ext_glGenTransformFeedbacksNV
#define wow64_ext_glGenVertexArrays umeshu_wow64_ext_glGenVertexArrays
#define wow64_ext_glGenVertexArraysAPPLE umeshu_wow64_ext_glGenVertexArraysAPPLE
#define wow64_ext_glGetActiveAtomicCounterBufferiv umeshu_wow64_ext_glGetActiveAtomicCounterBufferiv
#define wow64_ext_glGetActiveAttrib umeshu_wow64_ext_glGetActiveAttrib
#define wow64_ext_glGetActiveAttribARB umeshu_wow64_ext_glGetActiveAttribARB
#define wow64_ext_glGetActiveSubroutineName umeshu_wow64_ext_glGetActiveSubroutineName
#define wow64_ext_glGetActiveSubroutineUniformName umeshu_wow64_ext_glGetActiveSubroutineUniformName
#define wow64_ext_glGetActiveSubroutineUniformiv umeshu_wow64_ext_glGetActiveSubroutineUniformiv
#define wow64_ext_glGetActiveUniform umeshu_wow64_ext_glGetActiveUniform
#define wow64_ext_glGetActiveUniformARB umeshu_wow64_ext_glGetActiveUniformARB
#define wow64_ext_glGetActiveUniformBlockName umeshu_wow64_ext_glGetActiveUniformBlockName
#define wow64_ext_glGetActiveUniformBlockiv umeshu_wow64_ext_glGetActiveUniformBlockiv
#define wow64_ext_glGetActiveUniformName umeshu_wow64_ext_glGetActiveUniformName
#define wow64_ext_glGetActiveUniformsiv umeshu_wow64_ext_glGetActiveUniformsiv
#define wow64_ext_glGetActiveVaryingNV umeshu_wow64_ext_glGetActiveVaryingNV
#define wow64_ext_glGetArrayObjectfvATI umeshu_wow64_ext_glGetArrayObjectfvATI
#define wow64_ext_glGetArrayObjectivATI umeshu_wow64_ext_glGetArrayObjectivATI
#define wow64_ext_glGetAttachedObjectsARB umeshu_wow64_ext_glGetAttachedObjectsARB
#define wow64_ext_glGetAttachedShaders umeshu_wow64_ext_glGetAttachedShaders
#define wow64_ext_glGetAttribLocation umeshu_wow64_ext_glGetAttribLocation
#define wow64_ext_glGetAttribLocationARB umeshu_wow64_ext_glGetAttribLocationARB
#define wow64_ext_glGetBooleanIndexedvEXT umeshu_wow64_ext_glGetBooleanIndexedvEXT
#define wow64_ext_glGetBooleani_v umeshu_wow64_ext_glGetBooleani_v
#define wow64_ext_glGetBufferParameteri64v umeshu_wow64_ext_glGetBufferParameteri64v
#define wow64_ext_glGetBufferParameteriv umeshu_wow64_ext_glGetBufferParameteriv
#define wow64_ext_glGetBufferParameterivARB umeshu_wow64_ext_glGetBufferParameterivARB
#define wow64_ext_glGetBufferParameterui64vNV umeshu_wow64_ext_glGetBufferParameterui64vNV
#define wow64_ext_glGetBufferPointerv umeshu_wow64_ext_glGetBufferPointerv
#define wow64_ext_glGetBufferPointervARB umeshu_wow64_ext_glGetBufferPointervARB
#define wow64_ext_glGetBufferSubData umeshu_wow64_ext_glGetBufferSubData
#define wow64_ext_glGetBufferSubDataARB umeshu_wow64_ext_glGetBufferSubDataARB
#define wow64_ext_glGetClipPlanef umeshu_wow64_ext_glGetClipPlanef
#define wow64_ext_glGetClipPlanefOES umeshu_wow64_ext_glGetClipPlanefOES
#define wow64_ext_glGetClipPlanex umeshu_wow64_ext_glGetClipPlanex
#define wow64_ext_glGetClipPlanexOES umeshu_wow64_ext_glGetClipPlanexOES
#define wow64_ext_glGetColorTable umeshu_wow64_ext_glGetColorTable
#define wow64_ext_glGetColorTableEXT umeshu_wow64_ext_glGetColorTableEXT
#define wow64_ext_glGetColorTableParameterfv umeshu_wow64_ext_glGetColorTableParameterfv
#define wow64_ext_glGetColorTableParameterfvEXT umeshu_wow64_ext_glGetColorTableParameterfvEXT
#define wow64_ext_glGetColorTableParameterfvSGI umeshu_wow64_ext_glGetColorTableParameterfvSGI
#define wow64_ext_glGetColorTableParameteriv umeshu_wow64_ext_glGetColorTableParameteriv
#define wow64_ext_glGetColorTableParameterivEXT umeshu_wow64_ext_glGetColorTableParameterivEXT
#define wow64_ext_glGetColorTableParameterivSGI umeshu_wow64_ext_glGetColorTableParameterivSGI
#define wow64_ext_glGetColorTableSGI umeshu_wow64_ext_glGetColorTableSGI
#define wow64_ext_glGetCombinerInputParameterfvNV umeshu_wow64_ext_glGetCombinerInputParameterfvNV
#define wow64_ext_glGetCombinerInputParameterivNV umeshu_wow64_ext_glGetCombinerInputParameterivNV
#define wow64_ext_glGetCombinerOutputParameterfvNV umeshu_wow64_ext_glGetCombinerOutputParameterfvNV
#define wow64_ext_glGetCombinerOutputParameterivNV umeshu_wow64_ext_glGetCombinerOutputParameterivNV
#define wow64_ext_glGetCombinerStageParameterfvNV umeshu_wow64_ext_glGetCombinerStageParameterfvNV
#define wow64_ext_glGetCompressedMultiTexImageEXT umeshu_wow64_ext_glGetCompressedMultiTexImageEXT
#define wow64_ext_glGetCompressedTexImage umeshu_wow64_ext_glGetCompressedTexImage
#define wow64_ext_glGetCompressedTexImageARB umeshu_wow64_ext_glGetCompressedTexImageARB
#define wow64_ext_glGetCompressedTextureImage umeshu_wow64_ext_glGetCompressedTextureImage
#define wow64_ext_glGetCompressedTextureImageEXT umeshu_wow64_ext_glGetCompressedTextureImageEXT
#define wow64_ext_glGetCompressedTextureSubImage umeshu_wow64_ext_glGetCompressedTextureSubImage
#define wow64_ext_glGetConvolutionFilter umeshu_wow64_ext_glGetConvolutionFilter
#define wow64_ext_glGetConvolutionFilterEXT umeshu_wow64_ext_glGetConvolutionFilterEXT
#define wow64_ext_glGetConvolutionParameterfv umeshu_wow64_ext_glGetConvolutionParameterfv
#define wow64_ext_glGetConvolutionParameterfvEXT umeshu_wow64_ext_glGetConvolutionParameterfvEXT
#define wow64_ext_glGetConvolutionParameteriv umeshu_wow64_ext_glGetConvolutionParameteriv
#define wow64_ext_glGetConvolutionParameterivEXT umeshu_wow64_ext_glGetConvolutionParameterivEXT
#define wow64_ext_glGetConvolutionParameterxvOES umeshu_wow64_ext_glGetConvolutionParameterxvOES
#define wow64_ext_glGetCoverageModulationTableNV umeshu_wow64_ext_glGetCoverageModulationTableNV
#define wow64_ext_glGetDebugMessageLog umeshu_wow64_ext_glGetDebugMessageLog
#define wow64_ext_glGetDebugMessageLogAMD umeshu_wow64_ext_glGetDebugMessageLogAMD
#define wow64_ext_glGetDebugMessageLogARB umeshu_wow64_ext_glGetDebugMessageLogARB
#define wow64_ext_glGetDetailTexFuncSGIS umeshu_wow64_ext_glGetDetailTexFuncSGIS
#define wow64_ext_glGetDoubleIndexedvEXT umeshu_wow64_ext_glGetDoubleIndexedvEXT
#define wow64_ext_glGetDoublei_v umeshu_wow64_ext_glGetDoublei_v
#define wow64_ext_glGetDoublei_vEXT umeshu_wow64_ext_glGetDoublei_vEXT
#define wow64_ext_glGetFenceivNV umeshu_wow64_ext_glGetFenceivNV
#define wow64_ext_glGetFinalCombinerInputParameterfvNV umeshu_wow64_ext_glGetFinalCombinerInputParameterfvNV
#define wow64_ext_glGetFinalCombinerInputParameterivNV umeshu_wow64_ext_glGetFinalCombinerInputParameterivNV
#define wow64_ext_glGetFirstPerfQueryIdINTEL umeshu_wow64_ext_glGetFirstPerfQueryIdINTEL
#define wow64_ext_glGetFixedv umeshu_wow64_ext_glGetFixedv
#define wow64_ext_glGetFixedvOES umeshu_wow64_ext_glGetFixedvOES
#define wow64_ext_glGetFloatIndexedvEXT umeshu_wow64_ext_glGetFloatIndexedvEXT
#define wow64_ext_glGetFloati_v umeshu_wow64_ext_glGetFloati_v
#define wow64_ext_glGetFloati_vEXT umeshu_wow64_ext_glGetFloati_vEXT
#define wow64_ext_glGetFogFuncSGIS umeshu_wow64_ext_glGetFogFuncSGIS
#define wow64_ext_glGetFragDataIndex umeshu_wow64_ext_glGetFragDataIndex
#define wow64_ext_glGetFragDataLocation umeshu_wow64_ext_glGetFragDataLocation
#define wow64_ext_glGetFragDataLocationEXT umeshu_wow64_ext_glGetFragDataLocationEXT
#define wow64_ext_glGetFragmentLightfvSGIX umeshu_wow64_ext_glGetFragmentLightfvSGIX
#define wow64_ext_glGetFragmentLightivSGIX umeshu_wow64_ext_glGetFragmentLightivSGIX
#define wow64_ext_glGetFragmentMaterialfvSGIX umeshu_wow64_ext_glGetFragmentMaterialfvSGIX
#define wow64_ext_glGetFragmentMaterialivSGIX umeshu_wow64_ext_glGetFragmentMaterialivSGIX
#define wow64_ext_glGetFragmentShadingRatesEXT umeshu_wow64_ext_glGetFragmentShadingRatesEXT
#define wow64_ext_glGetFramebufferAttachmentParameteriv umeshu_wow64_ext_glGetFramebufferAttachmentParameteriv
#define wow64_ext_glGetFramebufferAttachmentParameterivEXT umeshu_wow64_ext_glGetFramebufferAttachmentParameterivEXT
#define wow64_ext_glGetFramebufferParameterfvAMD umeshu_wow64_ext_glGetFramebufferParameterfvAMD
#define wow64_ext_glGetFramebufferParameteriv umeshu_wow64_ext_glGetFramebufferParameteriv
#define wow64_ext_glGetFramebufferParameterivEXT umeshu_wow64_ext_glGetFramebufferParameterivEXT
#define wow64_ext_glGetFramebufferParameterivMESA umeshu_wow64_ext_glGetFramebufferParameterivMESA
#define wow64_ext_glGetHistogram umeshu_wow64_ext_glGetHistogram
#define wow64_ext_glGetHistogramEXT umeshu_wow64_ext_glGetHistogramEXT
#define wow64_ext_glGetHistogramParameterfv umeshu_wow64_ext_glGetHistogramParameterfv
#define wow64_ext_glGetHistogramParameterfvEXT umeshu_wow64_ext_glGetHistogramParameterfvEXT
#define wow64_ext_glGetHistogramParameteriv umeshu_wow64_ext_glGetHistogramParameteriv
#define wow64_ext_glGetHistogramParameterivEXT umeshu_wow64_ext_glGetHistogramParameterivEXT
#define wow64_ext_glGetHistogramParameterxvOES umeshu_wow64_ext_glGetHistogramParameterxvOES
#define wow64_ext_glGetImageTransformParameterfvHP umeshu_wow64_ext_glGetImageTransformParameterfvHP
#define wow64_ext_glGetImageTransformParameterivHP umeshu_wow64_ext_glGetImageTransformParameterivHP
#define wow64_ext_glGetInfoLogARB umeshu_wow64_ext_glGetInfoLogARB
#define wow64_ext_glGetInteger64i_v umeshu_wow64_ext_glGetInteger64i_v
#define wow64_ext_glGetInteger64v umeshu_wow64_ext_glGetInteger64v
#define wow64_ext_glGetIntegerIndexedvEXT umeshu_wow64_ext_glGetIntegerIndexedvEXT
#define wow64_ext_glGetIntegeri_v umeshu_wow64_ext_glGetIntegeri_v
#define wow64_ext_glGetIntegerui64i_vNV umeshu_wow64_ext_glGetIntegerui64i_vNV
#define wow64_ext_glGetIntegerui64vNV umeshu_wow64_ext_glGetIntegerui64vNV
#define wow64_ext_glGetInternalformatSampleivNV umeshu_wow64_ext_glGetInternalformatSampleivNV
#define wow64_ext_glGetInternalformati64v umeshu_wow64_ext_glGetInternalformati64v
#define wow64_ext_glGetInternalformativ umeshu_wow64_ext_glGetInternalformativ
#define wow64_ext_glGetInvariantBooleanvEXT umeshu_wow64_ext_glGetInvariantBooleanvEXT
#define wow64_ext_glGetInvariantFloatvEXT umeshu_wow64_ext_glGetInvariantFloatvEXT
#define wow64_ext_glGetInvariantIntegervEXT umeshu_wow64_ext_glGetInvariantIntegervEXT
#define wow64_ext_glGetLightxOES umeshu_wow64_ext_glGetLightxOES
#define wow64_ext_glGetLightxv umeshu_wow64_ext_glGetLightxv
#define wow64_ext_glGetListParameterfvSGIX umeshu_wow64_ext_glGetListParameterfvSGIX
#define wow64_ext_glGetListParameterivSGIX umeshu_wow64_ext_glGetListParameterivSGIX
#define wow64_ext_glGetLocalConstantBooleanvEXT umeshu_wow64_ext_glGetLocalConstantBooleanvEXT
#define wow64_ext_glGetLocalConstantFloatvEXT umeshu_wow64_ext_glGetLocalConstantFloatvEXT
#define wow64_ext_glGetLocalConstantIntegervEXT umeshu_wow64_ext_glGetLocalConstantIntegervEXT
#define wow64_ext_glGetMapAttribParameterfvNV umeshu_wow64_ext_glGetMapAttribParameterfvNV
#define wow64_ext_glGetMapAttribParameterivNV umeshu_wow64_ext_glGetMapAttribParameterivNV
#define wow64_ext_glGetMapControlPointsNV umeshu_wow64_ext_glGetMapControlPointsNV
#define wow64_ext_glGetMapParameterfvNV umeshu_wow64_ext_glGetMapParameterfvNV
#define wow64_ext_glGetMapParameterivNV umeshu_wow64_ext_glGetMapParameterivNV
#define wow64_ext_glGetMapxvOES umeshu_wow64_ext_glGetMapxvOES
#define wow64_ext_glGetMaterialxv umeshu_wow64_ext_glGetMaterialxv
#define wow64_ext_glGetMemoryObjectDetachedResourcesuivNV umeshu_wow64_ext_glGetMemoryObjectDetachedResourcesuivNV
#define wow64_ext_glGetMemoryObjectParameterivEXT umeshu_wow64_ext_glGetMemoryObjectParameterivEXT
#define wow64_ext_glGetMinmax umeshu_wow64_ext_glGetMinmax
#define wow64_ext_glGetMinmaxEXT umeshu_wow64_ext_glGetMinmaxEXT
#define wow64_ext_glGetMinmaxParameterfv umeshu_wow64_ext_glGetMinmaxParameterfv
#define wow64_ext_glGetMinmaxParameterfvEXT umeshu_wow64_ext_glGetMinmaxParameterfvEXT
#define wow64_ext_glGetMinmaxParameteriv umeshu_wow64_ext_glGetMinmaxParameteriv
#define wow64_ext_glGetMinmaxParameterivEXT umeshu_wow64_ext_glGetMinmaxParameterivEXT
#define wow64_ext_glGetMultiTexEnvfvEXT umeshu_wow64_ext_glGetMultiTexEnvfvEXT
#define wow64_ext_glGetMultiTexEnvivEXT umeshu_wow64_ext_glGetMultiTexEnvivEXT
#define wow64_ext_glGetMultiTexGendvEXT umeshu_wow64_ext_glGetMultiTexGendvEXT
#define wow64_ext_glGetMultiTexGenfvEXT umeshu_wow64_ext_glGetMultiTexGenfvEXT
#define wow64_ext_glGetMultiTexGenivEXT umeshu_wow64_ext_glGetMultiTexGenivEXT
#define wow64_ext_glGetMultiTexImageEXT umeshu_wow64_ext_glGetMultiTexImageEXT
#define wow64_ext_glGetMultiTexLevelParameterfvEXT umeshu_wow64_ext_glGetMultiTexLevelParameterfvEXT
#define wow64_ext_glGetMultiTexLevelParameterivEXT umeshu_wow64_ext_glGetMultiTexLevelParameterivEXT
#define wow64_ext_glGetMultiTexParameterIivEXT umeshu_wow64_ext_glGetMultiTexParameterIivEXT
#define wow64_ext_glGetMultiTexParameterIuivEXT umeshu_wow64_ext_glGetMultiTexParameterIuivEXT
#define wow64_ext_glGetMultiTexParameterfvEXT umeshu_wow64_ext_glGetMultiTexParameterfvEXT
#define wow64_ext_glGetMultiTexParameterivEXT umeshu_wow64_ext_glGetMultiTexParameterivEXT
#define wow64_ext_glGetMultisamplefv umeshu_wow64_ext_glGetMultisamplefv
#define wow64_ext_glGetMultisamplefvNV umeshu_wow64_ext_glGetMultisamplefvNV
#define wow64_ext_glGetNamedBufferParameteri64v umeshu_wow64_ext_glGetNamedBufferParameteri64v
#define wow64_ext_glGetNamedBufferParameteriv umeshu_wow64_ext_glGetNamedBufferParameteriv
#define wow64_ext_glGetNamedBufferParameterivEXT umeshu_wow64_ext_glGetNamedBufferParameterivEXT
#define wow64_ext_glGetNamedBufferParameterui64vNV umeshu_wow64_ext_glGetNamedBufferParameterui64vNV
#define wow64_ext_glGetNamedBufferPointerv umeshu_wow64_ext_glGetNamedBufferPointerv
#define wow64_ext_glGetNamedBufferPointervEXT umeshu_wow64_ext_glGetNamedBufferPointervEXT
#define wow64_ext_glGetNamedBufferSubData umeshu_wow64_ext_glGetNamedBufferSubData
#define wow64_ext_glGetNamedBufferSubDataEXT umeshu_wow64_ext_glGetNamedBufferSubDataEXT
#define wow64_ext_glGetNamedFramebufferAttachmentParameteriv umeshu_wow64_ext_glGetNamedFramebufferAttachmentParameteriv
#define wow64_ext_glGetNamedFramebufferAttachmentParameterivEXT umeshu_wow64_ext_glGetNamedFramebufferAttachmentParameterivEXT
#define wow64_ext_glGetNamedFramebufferParameterfvAMD umeshu_wow64_ext_glGetNamedFramebufferParameterfvAMD
#define wow64_ext_glGetNamedFramebufferParameteriv umeshu_wow64_ext_glGetNamedFramebufferParameteriv
#define wow64_ext_glGetNamedFramebufferParameterivEXT umeshu_wow64_ext_glGetNamedFramebufferParameterivEXT
#define wow64_ext_glGetNamedProgramLocalParameterIivEXT umeshu_wow64_ext_glGetNamedProgramLocalParameterIivEXT
#define wow64_ext_glGetNamedProgramLocalParameterIuivEXT umeshu_wow64_ext_glGetNamedProgramLocalParameterIuivEXT
#define wow64_ext_glGetNamedProgramLocalParameterdvEXT umeshu_wow64_ext_glGetNamedProgramLocalParameterdvEXT
#define wow64_ext_glGetNamedProgramLocalParameterfvEXT umeshu_wow64_ext_glGetNamedProgramLocalParameterfvEXT
#define wow64_ext_glGetNamedProgramStringEXT umeshu_wow64_ext_glGetNamedProgramStringEXT
#define wow64_ext_glGetNamedProgramivEXT umeshu_wow64_ext_glGetNamedProgramivEXT
#define wow64_ext_glGetNamedRenderbufferParameteriv umeshu_wow64_ext_glGetNamedRenderbufferParameteriv
#define wow64_ext_glGetNamedRenderbufferParameterivEXT umeshu_wow64_ext_glGetNamedRenderbufferParameterivEXT
#define wow64_ext_glGetNamedStringARB umeshu_wow64_ext_glGetNamedStringARB
#define wow64_ext_glGetNamedStringivARB umeshu_wow64_ext_glGetNamedStringivARB
#define wow64_ext_glGetNextPerfQueryIdINTEL umeshu_wow64_ext_glGetNextPerfQueryIdINTEL
#define wow64_ext_glGetObjectBufferfvATI umeshu_wow64_ext_glGetObjectBufferfvATI
#define wow64_ext_glGetObjectBufferivATI umeshu_wow64_ext_glGetObjectBufferivATI
#define wow64_ext_glGetObjectLabel umeshu_wow64_ext_glGetObjectLabel
#define wow64_ext_glGetObjectLabelEXT umeshu_wow64_ext_glGetObjectLabelEXT
#define wow64_ext_glGetObjectParameterfvARB umeshu_wow64_ext_glGetObjectParameterfvARB
#define wow64_ext_glGetObjectParameterivAPPLE umeshu_wow64_ext_glGetObjectParameterivAPPLE
#define wow64_ext_glGetObjectParameterivARB umeshu_wow64_ext_glGetObjectParameterivARB
#define wow64_ext_glGetObjectPtrLabel umeshu_wow64_ext_glGetObjectPtrLabel
#define wow64_ext_glGetOcclusionQueryivNV umeshu_wow64_ext_glGetOcclusionQueryivNV
#define wow64_ext_glGetOcclusionQueryuivNV umeshu_wow64_ext_glGetOcclusionQueryuivNV
#define wow64_ext_glGetPathColorGenfvNV umeshu_wow64_ext_glGetPathColorGenfvNV
#define wow64_ext_glGetPathColorGenivNV umeshu_wow64_ext_glGetPathColorGenivNV
#define wow64_ext_glGetPathCommandsNV umeshu_wow64_ext_glGetPathCommandsNV
#define wow64_ext_glGetPathCoordsNV umeshu_wow64_ext_glGetPathCoordsNV
#define wow64_ext_glGetPathDashArrayNV umeshu_wow64_ext_glGetPathDashArrayNV
#define wow64_ext_glGetPathMetricRangeNV umeshu_wow64_ext_glGetPathMetricRangeNV
#define wow64_ext_glGetPathMetricsNV umeshu_wow64_ext_glGetPathMetricsNV
#define wow64_ext_glGetPathParameterfvNV umeshu_wow64_ext_glGetPathParameterfvNV
#define wow64_ext_glGetPathParameterivNV umeshu_wow64_ext_glGetPathParameterivNV
#define wow64_ext_glGetPathSpacingNV umeshu_wow64_ext_glGetPathSpacingNV
#define wow64_ext_glGetPathTexGenfvNV umeshu_wow64_ext_glGetPathTexGenfvNV
#define wow64_ext_glGetPathTexGenivNV umeshu_wow64_ext_glGetPathTexGenivNV
#define wow64_ext_glGetPerfCounterInfoINTEL umeshu_wow64_ext_glGetPerfCounterInfoINTEL
#define wow64_ext_glGetPerfMonitorCounterDataAMD umeshu_wow64_ext_glGetPerfMonitorCounterDataAMD
#define wow64_ext_glGetPerfMonitorCounterInfoAMD umeshu_wow64_ext_glGetPerfMonitorCounterInfoAMD
#define wow64_ext_glGetPerfMonitorCounterStringAMD umeshu_wow64_ext_glGetPerfMonitorCounterStringAMD
#define wow64_ext_glGetPerfMonitorCountersAMD umeshu_wow64_ext_glGetPerfMonitorCountersAMD
#define wow64_ext_glGetPerfMonitorGroupStringAMD umeshu_wow64_ext_glGetPerfMonitorGroupStringAMD
#define wow64_ext_glGetPerfMonitorGroupsAMD umeshu_wow64_ext_glGetPerfMonitorGroupsAMD
#define wow64_ext_glGetPerfQueryDataINTEL umeshu_wow64_ext_glGetPerfQueryDataINTEL
#define wow64_ext_glGetPerfQueryIdByNameINTEL umeshu_wow64_ext_glGetPerfQueryIdByNameINTEL
#define wow64_ext_glGetPerfQueryInfoINTEL umeshu_wow64_ext_glGetPerfQueryInfoINTEL
#define wow64_ext_glGetPixelMapxv umeshu_wow64_ext_glGetPixelMapxv
#define wow64_ext_glGetPixelTexGenParameterfvSGIS umeshu_wow64_ext_glGetPixelTexGenParameterfvSGIS
#define wow64_ext_glGetPixelTexGenParameterivSGIS umeshu_wow64_ext_glGetPixelTexGenParameterivSGIS
#define wow64_ext_glGetPixelTransformParameterfvEXT umeshu_wow64_ext_glGetPixelTransformParameterfvEXT
#define wow64_ext_glGetPixelTransformParameterivEXT umeshu_wow64_ext_glGetPixelTransformParameterivEXT
#define wow64_ext_glGetPointerIndexedvEXT umeshu_wow64_ext_glGetPointerIndexedvEXT
#define wow64_ext_glGetPointeri_vEXT umeshu_wow64_ext_glGetPointeri_vEXT
#define wow64_ext_glGetPointervEXT umeshu_wow64_ext_glGetPointervEXT
#define wow64_ext_glGetProgramBinary umeshu_wow64_ext_glGetProgramBinary
#define wow64_ext_glGetProgramEnvParameterIivNV umeshu_wow64_ext_glGetProgramEnvParameterIivNV
#define wow64_ext_glGetProgramEnvParameterIuivNV umeshu_wow64_ext_glGetProgramEnvParameterIuivNV
#define wow64_ext_glGetProgramEnvParameterdvARB umeshu_wow64_ext_glGetProgramEnvParameterdvARB
#define wow64_ext_glGetProgramEnvParameterfvARB umeshu_wow64_ext_glGetProgramEnvParameterfvARB
#define wow64_ext_glGetProgramInfoLog umeshu_wow64_ext_glGetProgramInfoLog
#define wow64_ext_glGetProgramInterfaceiv umeshu_wow64_ext_glGetProgramInterfaceiv
#define wow64_ext_glGetProgramLocalParameterIivNV umeshu_wow64_ext_glGetProgramLocalParameterIivNV
#define wow64_ext_glGetProgramLocalParameterIuivNV umeshu_wow64_ext_glGetProgramLocalParameterIuivNV
#define wow64_ext_glGetProgramLocalParameterdvARB umeshu_wow64_ext_glGetProgramLocalParameterdvARB
#define wow64_ext_glGetProgramLocalParameterfvARB umeshu_wow64_ext_glGetProgramLocalParameterfvARB
#define wow64_ext_glGetProgramNamedParameterdvNV umeshu_wow64_ext_glGetProgramNamedParameterdvNV
#define wow64_ext_glGetProgramNamedParameterfvNV umeshu_wow64_ext_glGetProgramNamedParameterfvNV
#define wow64_ext_glGetProgramParameterdvNV umeshu_wow64_ext_glGetProgramParameterdvNV
#define wow64_ext_glGetProgramParameterfvNV umeshu_wow64_ext_glGetProgramParameterfvNV
#define wow64_ext_glGetProgramPipelineInfoLog umeshu_wow64_ext_glGetProgramPipelineInfoLog
#define wow64_ext_glGetProgramPipelineiv umeshu_wow64_ext_glGetProgramPipelineiv
#define wow64_ext_glGetProgramResourceIndex umeshu_wow64_ext_glGetProgramResourceIndex
#define wow64_ext_glGetProgramResourceLocation umeshu_wow64_ext_glGetProgramResourceLocation
#define wow64_ext_glGetProgramResourceLocationIndex umeshu_wow64_ext_glGetProgramResourceLocationIndex
#define wow64_ext_glGetProgramResourceName umeshu_wow64_ext_glGetProgramResourceName
#define wow64_ext_glGetProgramResourcefvNV umeshu_wow64_ext_glGetProgramResourcefvNV
#define wow64_ext_glGetProgramResourceiv umeshu_wow64_ext_glGetProgramResourceiv
#define wow64_ext_glGetProgramStageiv umeshu_wow64_ext_glGetProgramStageiv
#define wow64_ext_glGetProgramStringARB umeshu_wow64_ext_glGetProgramStringARB
#define wow64_ext_glGetProgramStringNV umeshu_wow64_ext_glGetProgramStringNV
#define wow64_ext_glGetProgramSubroutineParameteruivNV umeshu_wow64_ext_glGetProgramSubroutineParameteruivNV
#define wow64_ext_glGetProgramiv umeshu_wow64_ext_glGetProgramiv
#define wow64_ext_glGetProgramivARB umeshu_wow64_ext_glGetProgramivARB
#define wow64_ext_glGetProgramivNV umeshu_wow64_ext_glGetProgramivNV
#define wow64_ext_glGetQueryIndexediv umeshu_wow64_ext_glGetQueryIndexediv
#define wow64_ext_glGetQueryObjecti64v umeshu_wow64_ext_glGetQueryObjecti64v
#define wow64_ext_glGetQueryObjecti64vEXT umeshu_wow64_ext_glGetQueryObjecti64vEXT
#define wow64_ext_glGetQueryObjectiv umeshu_wow64_ext_glGetQueryObjectiv
#define wow64_ext_glGetQueryObjectivARB umeshu_wow64_ext_glGetQueryObjectivARB
#define wow64_ext_glGetQueryObjectui64v umeshu_wow64_ext_glGetQueryObjectui64v
#define wow64_ext_glGetQueryObjectui64vEXT umeshu_wow64_ext_glGetQueryObjectui64vEXT
#define wow64_ext_glGetQueryObjectuiv umeshu_wow64_ext_glGetQueryObjectuiv
#define wow64_ext_glGetQueryObjectuivARB umeshu_wow64_ext_glGetQueryObjectuivARB
#define wow64_ext_glGetQueryiv umeshu_wow64_ext_glGetQueryiv
#define wow64_ext_glGetQueryivARB umeshu_wow64_ext_glGetQueryivARB
#define wow64_ext_glGetRenderbufferParameteriv umeshu_wow64_ext_glGetRenderbufferParameteriv
#define wow64_ext_glGetRenderbufferParameterivEXT umeshu_wow64_ext_glGetRenderbufferParameterivEXT
#define wow64_ext_glGetSamplerParameterIiv umeshu_wow64_ext_glGetSamplerParameterIiv
#define wow64_ext_glGetSamplerParameterIuiv umeshu_wow64_ext_glGetSamplerParameterIuiv
#define wow64_ext_glGetSamplerParameterfv umeshu_wow64_ext_glGetSamplerParameterfv
#define wow64_ext_glGetSamplerParameteriv umeshu_wow64_ext_glGetSamplerParameteriv
#define wow64_ext_glGetSemaphoreParameterivNV umeshu_wow64_ext_glGetSemaphoreParameterivNV
#define wow64_ext_glGetSemaphoreParameterui64vEXT umeshu_wow64_ext_glGetSemaphoreParameterui64vEXT
#define wow64_ext_glGetSeparableFilter umeshu_wow64_ext_glGetSeparableFilter
#define wow64_ext_glGetSeparableFilterEXT umeshu_wow64_ext_glGetSeparableFilterEXT
#define wow64_ext_glGetShaderInfoLog umeshu_wow64_ext_glGetShaderInfoLog
#define wow64_ext_glGetShaderPrecisionFormat umeshu_wow64_ext_glGetShaderPrecisionFormat
#define wow64_ext_glGetShaderSource umeshu_wow64_ext_glGetShaderSource
#define wow64_ext_glGetShaderSourceARB umeshu_wow64_ext_glGetShaderSourceARB
#define wow64_ext_glGetShaderiv umeshu_wow64_ext_glGetShaderiv
#define wow64_ext_glGetShadingRateImagePaletteNV umeshu_wow64_ext_glGetShadingRateImagePaletteNV
#define wow64_ext_glGetShadingRateSampleLocationivNV umeshu_wow64_ext_glGetShadingRateSampleLocationivNV
#define wow64_ext_glGetSharpenTexFuncSGIS umeshu_wow64_ext_glGetSharpenTexFuncSGIS
#define wow64_ext_glGetStringi umeshu_wow64_ext_glGetStringi
#define wow64_ext_glGetSubroutineIndex umeshu_wow64_ext_glGetSubroutineIndex
#define wow64_ext_glGetSubroutineUniformLocation umeshu_wow64_ext_glGetSubroutineUniformLocation
#define wow64_ext_glGetSynciv umeshu_wow64_ext_glGetSynciv
#define wow64_ext_glGetTexBumpParameterfvATI umeshu_wow64_ext_glGetTexBumpParameterfvATI
#define wow64_ext_glGetTexBumpParameterivATI umeshu_wow64_ext_glGetTexBumpParameterivATI
#define wow64_ext_glGetTexEnvxv umeshu_wow64_ext_glGetTexEnvxv
#define wow64_ext_glGetTexEnvxvOES umeshu_wow64_ext_glGetTexEnvxvOES
#define wow64_ext_glGetTexFilterFuncSGIS umeshu_wow64_ext_glGetTexFilterFuncSGIS
#define wow64_ext_glGetTexGenxvOES umeshu_wow64_ext_glGetTexGenxvOES
#define wow64_ext_glGetTexLevelParameterxvOES umeshu_wow64_ext_glGetTexLevelParameterxvOES
#define wow64_ext_glGetTexParameterIiv umeshu_wow64_ext_glGetTexParameterIiv
#define wow64_ext_glGetTexParameterIivEXT umeshu_wow64_ext_glGetTexParameterIivEXT
#define wow64_ext_glGetTexParameterIuiv umeshu_wow64_ext_glGetTexParameterIuiv
#define wow64_ext_glGetTexParameterIuivEXT umeshu_wow64_ext_glGetTexParameterIuivEXT
#define wow64_ext_glGetTexParameterPointervAPPLE umeshu_wow64_ext_glGetTexParameterPointervAPPLE
#define wow64_ext_glGetTexParameterxv umeshu_wow64_ext_glGetTexParameterxv
#define wow64_ext_glGetTexParameterxvOES umeshu_wow64_ext_glGetTexParameterxvOES
#define wow64_ext_glGetTextureImage umeshu_wow64_ext_glGetTextureImage
#define wow64_ext_glGetTextureImageEXT umeshu_wow64_ext_glGetTextureImageEXT
#define wow64_ext_glGetTextureLevelParameterfv umeshu_wow64_ext_glGetTextureLevelParameterfv
#define wow64_ext_glGetTextureLevelParameterfvEXT umeshu_wow64_ext_glGetTextureLevelParameterfvEXT
#define wow64_ext_glGetTextureLevelParameteriv umeshu_wow64_ext_glGetTextureLevelParameteriv
#define wow64_ext_glGetTextureLevelParameterivEXT umeshu_wow64_ext_glGetTextureLevelParameterivEXT
#define wow64_ext_glGetTextureParameterIiv umeshu_wow64_ext_glGetTextureParameterIiv
#define wow64_ext_glGetTextureParameterIivEXT umeshu_wow64_ext_glGetTextureParameterIivEXT
#define wow64_ext_glGetTextureParameterIuiv umeshu_wow64_ext_glGetTextureParameterIuiv
#define wow64_ext_glGetTextureParameterIuivEXT umeshu_wow64_ext_glGetTextureParameterIuivEXT
#define wow64_ext_glGetTextureParameterfv umeshu_wow64_ext_glGetTextureParameterfv
#define wow64_ext_glGetTextureParameterfvEXT umeshu_wow64_ext_glGetTextureParameterfvEXT
#define wow64_ext_glGetTextureParameteriv umeshu_wow64_ext_glGetTextureParameteriv
#define wow64_ext_glGetTextureParameterivEXT umeshu_wow64_ext_glGetTextureParameterivEXT
#define wow64_ext_glGetTextureSubImage umeshu_wow64_ext_glGetTextureSubImage
#define wow64_ext_glGetTrackMatrixivNV umeshu_wow64_ext_glGetTrackMatrixivNV
#define wow64_ext_glGetTransformFeedbackVarying umeshu_wow64_ext_glGetTransformFeedbackVarying
#define wow64_ext_glGetTransformFeedbackVaryingEXT umeshu_wow64_ext_glGetTransformFeedbackVaryingEXT
#define wow64_ext_glGetTransformFeedbackVaryingNV umeshu_wow64_ext_glGetTransformFeedbackVaryingNV
#define wow64_ext_glGetTransformFeedbacki64_v umeshu_wow64_ext_glGetTransformFeedbacki64_v
#define wow64_ext_glGetTransformFeedbacki_v umeshu_wow64_ext_glGetTransformFeedbacki_v
#define wow64_ext_glGetTransformFeedbackiv umeshu_wow64_ext_glGetTransformFeedbackiv
#define wow64_ext_glGetUniformBlockIndex umeshu_wow64_ext_glGetUniformBlockIndex
#define wow64_ext_glGetUniformIndices umeshu_wow64_ext_glGetUniformIndices
#define wow64_ext_glGetUniformLocation umeshu_wow64_ext_glGetUniformLocation
#define wow64_ext_glGetUniformLocationARB umeshu_wow64_ext_glGetUniformLocationARB
#define wow64_ext_glGetUniformOffsetEXT umeshu_wow64_ext_glGetUniformOffsetEXT
#define wow64_ext_glGetUniformSubroutineuiv umeshu_wow64_ext_glGetUniformSubroutineuiv
#define wow64_ext_glGetUniformdv umeshu_wow64_ext_glGetUniformdv
#define wow64_ext_glGetUniformfv umeshu_wow64_ext_glGetUniformfv
#define wow64_ext_glGetUniformfvARB umeshu_wow64_ext_glGetUniformfvARB
#define wow64_ext_glGetUniformi64vARB umeshu_wow64_ext_glGetUniformi64vARB
#define wow64_ext_glGetUniformi64vNV umeshu_wow64_ext_glGetUniformi64vNV
#define wow64_ext_glGetUniformiv umeshu_wow64_ext_glGetUniformiv
#define wow64_ext_glGetUniformivARB umeshu_wow64_ext_glGetUniformivARB
#define wow64_ext_glGetUniformui64vARB umeshu_wow64_ext_glGetUniformui64vARB
#define wow64_ext_glGetUniformui64vNV umeshu_wow64_ext_glGetUniformui64vNV
#define wow64_ext_glGetUniformuiv umeshu_wow64_ext_glGetUniformuiv
#define wow64_ext_glGetUniformuivEXT umeshu_wow64_ext_glGetUniformuivEXT
#define wow64_ext_glGetUnsignedBytei_vEXT umeshu_wow64_ext_glGetUnsignedBytei_vEXT
#define wow64_ext_glGetUnsignedBytevEXT umeshu_wow64_ext_glGetUnsignedBytevEXT
#define wow64_ext_glGetVariantArrayObjectfvATI umeshu_wow64_ext_glGetVariantArrayObjectfvATI
#define wow64_ext_glGetVariantArrayObjectivATI umeshu_wow64_ext_glGetVariantArrayObjectivATI
#define wow64_ext_glGetVariantBooleanvEXT umeshu_wow64_ext_glGetVariantBooleanvEXT
#define wow64_ext_glGetVariantFloatvEXT umeshu_wow64_ext_glGetVariantFloatvEXT
#define wow64_ext_glGetVariantIntegervEXT umeshu_wow64_ext_glGetVariantIntegervEXT
#define wow64_ext_glGetVariantPointervEXT umeshu_wow64_ext_glGetVariantPointervEXT
#define wow64_ext_glGetVaryingLocationNV umeshu_wow64_ext_glGetVaryingLocationNV
#define wow64_ext_glGetVertexArrayIndexed64iv umeshu_wow64_ext_glGetVertexArrayIndexed64iv
#define wow64_ext_glGetVertexArrayIndexediv umeshu_wow64_ext_glGetVertexArrayIndexediv
#define wow64_ext_glGetVertexArrayIntegeri_vEXT umeshu_wow64_ext_glGetVertexArrayIntegeri_vEXT
#define wow64_ext_glGetVertexArrayIntegervEXT umeshu_wow64_ext_glGetVertexArrayIntegervEXT
#define wow64_ext_glGetVertexArrayPointeri_vEXT umeshu_wow64_ext_glGetVertexArrayPointeri_vEXT
#define wow64_ext_glGetVertexArrayPointervEXT umeshu_wow64_ext_glGetVertexArrayPointervEXT
#define wow64_ext_glGetVertexArrayiv umeshu_wow64_ext_glGetVertexArrayiv
#define wow64_ext_glGetVertexAttribArrayObjectfvATI umeshu_wow64_ext_glGetVertexAttribArrayObjectfvATI
#define wow64_ext_glGetVertexAttribArrayObjectivATI umeshu_wow64_ext_glGetVertexAttribArrayObjectivATI
#define wow64_ext_glGetVertexAttribIiv umeshu_wow64_ext_glGetVertexAttribIiv
#define wow64_ext_glGetVertexAttribIivEXT umeshu_wow64_ext_glGetVertexAttribIivEXT
#define wow64_ext_glGetVertexAttribIuiv umeshu_wow64_ext_glGetVertexAttribIuiv
#define wow64_ext_glGetVertexAttribIuivEXT umeshu_wow64_ext_glGetVertexAttribIuivEXT
#define wow64_ext_glGetVertexAttribLdv umeshu_wow64_ext_glGetVertexAttribLdv
#define wow64_ext_glGetVertexAttribLdvEXT umeshu_wow64_ext_glGetVertexAttribLdvEXT
#define wow64_ext_glGetVertexAttribLi64vNV umeshu_wow64_ext_glGetVertexAttribLi64vNV
#define wow64_ext_glGetVertexAttribLui64vARB umeshu_wow64_ext_glGetVertexAttribLui64vARB
#define wow64_ext_glGetVertexAttribLui64vNV umeshu_wow64_ext_glGetVertexAttribLui64vNV
#define wow64_ext_glGetVertexAttribPointerv umeshu_wow64_ext_glGetVertexAttribPointerv
#define wow64_ext_glGetVertexAttribPointervARB umeshu_wow64_ext_glGetVertexAttribPointervARB
#define wow64_ext_glGetVertexAttribPointervNV umeshu_wow64_ext_glGetVertexAttribPointervNV
#define wow64_ext_glGetVertexAttribdv umeshu_wow64_ext_glGetVertexAttribdv
#define wow64_ext_glGetVertexAttribdvARB umeshu_wow64_ext_glGetVertexAttribdvARB
#define wow64_ext_glGetVertexAttribdvNV umeshu_wow64_ext_glGetVertexAttribdvNV
#define wow64_ext_glGetVertexAttribfv umeshu_wow64_ext_glGetVertexAttribfv
#define wow64_ext_glGetVertexAttribfvARB umeshu_wow64_ext_glGetVertexAttribfvARB
#define wow64_ext_glGetVertexAttribfvNV umeshu_wow64_ext_glGetVertexAttribfvNV
#define wow64_ext_glGetVertexAttribiv umeshu_wow64_ext_glGetVertexAttribiv
#define wow64_ext_glGetVertexAttribivARB umeshu_wow64_ext_glGetVertexAttribivARB
#define wow64_ext_glGetVertexAttribivNV umeshu_wow64_ext_glGetVertexAttribivNV
#define wow64_ext_glGetVideoCaptureStreamdvNV umeshu_wow64_ext_glGetVideoCaptureStreamdvNV
#define wow64_ext_glGetVideoCaptureStreamfvNV umeshu_wow64_ext_glGetVideoCaptureStreamfvNV
#define wow64_ext_glGetVideoCaptureStreamivNV umeshu_wow64_ext_glGetVideoCaptureStreamivNV
#define wow64_ext_glGetVideoCaptureivNV umeshu_wow64_ext_glGetVideoCaptureivNV
#define wow64_ext_glGetVideoi64vNV umeshu_wow64_ext_glGetVideoi64vNV
#define wow64_ext_glGetVideoivNV umeshu_wow64_ext_glGetVideoivNV
#define wow64_ext_glGetVideoui64vNV umeshu_wow64_ext_glGetVideoui64vNV
#define wow64_ext_glGetVideouivNV umeshu_wow64_ext_glGetVideouivNV
#define wow64_ext_glGetVkProcAddrNV umeshu_wow64_ext_glGetVkProcAddrNV
#define wow64_ext_glGetnColorTable umeshu_wow64_ext_glGetnColorTable
#define wow64_ext_glGetnColorTableARB umeshu_wow64_ext_glGetnColorTableARB
#define wow64_ext_glGetnCompressedTexImage umeshu_wow64_ext_glGetnCompressedTexImage
#define wow64_ext_glGetnCompressedTexImageARB umeshu_wow64_ext_glGetnCompressedTexImageARB
#define wow64_ext_glGetnConvolutionFilter umeshu_wow64_ext_glGetnConvolutionFilter
#define wow64_ext_glGetnConvolutionFilterARB umeshu_wow64_ext_glGetnConvolutionFilterARB
#define wow64_ext_glGetnHistogram umeshu_wow64_ext_glGetnHistogram
#define wow64_ext_glGetnHistogramARB umeshu_wow64_ext_glGetnHistogramARB
#define wow64_ext_glGetnMapdv umeshu_wow64_ext_glGetnMapdv
#define wow64_ext_glGetnMapdvARB umeshu_wow64_ext_glGetnMapdvARB
#define wow64_ext_glGetnMapfv umeshu_wow64_ext_glGetnMapfv
#define wow64_ext_glGetnMapfvARB umeshu_wow64_ext_glGetnMapfvARB
#define wow64_ext_glGetnMapiv umeshu_wow64_ext_glGetnMapiv
#define wow64_ext_glGetnMapivARB umeshu_wow64_ext_glGetnMapivARB
#define wow64_ext_glGetnMinmax umeshu_wow64_ext_glGetnMinmax
#define wow64_ext_glGetnMinmaxARB umeshu_wow64_ext_glGetnMinmaxARB
#define wow64_ext_glGetnPixelMapfv umeshu_wow64_ext_glGetnPixelMapfv
#define wow64_ext_glGetnPixelMapfvARB umeshu_wow64_ext_glGetnPixelMapfvARB
#define wow64_ext_glGetnPixelMapuiv umeshu_wow64_ext_glGetnPixelMapuiv
#define wow64_ext_glGetnPixelMapuivARB umeshu_wow64_ext_glGetnPixelMapuivARB
#define wow64_ext_glGetnPixelMapusv umeshu_wow64_ext_glGetnPixelMapusv
#define wow64_ext_glGetnPixelMapusvARB umeshu_wow64_ext_glGetnPixelMapusvARB
#define wow64_ext_glGetnPolygonStipple umeshu_wow64_ext_glGetnPolygonStipple
#define wow64_ext_glGetnPolygonStippleARB umeshu_wow64_ext_glGetnPolygonStippleARB
#define wow64_ext_glGetnSeparableFilter umeshu_wow64_ext_glGetnSeparableFilter
#define wow64_ext_glGetnSeparableFilterARB umeshu_wow64_ext_glGetnSeparableFilterARB
#define wow64_ext_glGetnTexImage umeshu_wow64_ext_glGetnTexImage
#define wow64_ext_glGetnTexImageARB umeshu_wow64_ext_glGetnTexImageARB
#define wow64_ext_glGetnUniformdv umeshu_wow64_ext_glGetnUniformdv
#define wow64_ext_glGetnUniformdvARB umeshu_wow64_ext_glGetnUniformdvARB
#define wow64_ext_glGetnUniformfv umeshu_wow64_ext_glGetnUniformfv
#define wow64_ext_glGetnUniformfvARB umeshu_wow64_ext_glGetnUniformfvARB
#define wow64_ext_glGetnUniformi64vARB umeshu_wow64_ext_glGetnUniformi64vARB
#define wow64_ext_glGetnUniformiv umeshu_wow64_ext_glGetnUniformiv
#define wow64_ext_glGetnUniformivARB umeshu_wow64_ext_glGetnUniformivARB
#define wow64_ext_glGetnUniformui64vARB umeshu_wow64_ext_glGetnUniformui64vARB
#define wow64_ext_glGetnUniformuiv umeshu_wow64_ext_glGetnUniformuiv
#define wow64_ext_glGetnUniformuivARB umeshu_wow64_ext_glGetnUniformuivARB
#define wow64_ext_glIglooInterfaceSGIX umeshu_wow64_ext_glIglooInterfaceSGIX
#define wow64_ext_glImageTransformParameterfvHP umeshu_wow64_ext_glImageTransformParameterfvHP
#define wow64_ext_glImageTransformParameterivHP umeshu_wow64_ext_glImageTransformParameterivHP
#define wow64_ext_glImportMemoryWin32HandleEXT umeshu_wow64_ext_glImportMemoryWin32HandleEXT
#define wow64_ext_glImportMemoryWin32NameEXT umeshu_wow64_ext_glImportMemoryWin32NameEXT
#define wow64_ext_glImportSemaphoreWin32HandleEXT umeshu_wow64_ext_glImportSemaphoreWin32HandleEXT
#define wow64_ext_glImportSemaphoreWin32NameEXT umeshu_wow64_ext_glImportSemaphoreWin32NameEXT
#define wow64_ext_glImportSyncEXT umeshu_wow64_ext_glImportSyncEXT
#define wow64_ext_glIndexPointerEXT umeshu_wow64_ext_glIndexPointerEXT
#define wow64_ext_glIndexPointerListIBM umeshu_wow64_ext_glIndexPointerListIBM
#define wow64_ext_glIndexxvOES umeshu_wow64_ext_glIndexxvOES
#define wow64_ext_glInsertEventMarkerEXT umeshu_wow64_ext_glInsertEventMarkerEXT
#define wow64_ext_glInstrumentsBufferSGIX umeshu_wow64_ext_glInstrumentsBufferSGIX
#define wow64_ext_glInvalidateFramebuffer umeshu_wow64_ext_glInvalidateFramebuffer
#define wow64_ext_glInvalidateNamedFramebufferData umeshu_wow64_ext_glInvalidateNamedFramebufferData
#define wow64_ext_glInvalidateNamedFramebufferSubData umeshu_wow64_ext_glInvalidateNamedFramebufferSubData
#define wow64_ext_glInvalidateSubFramebuffer umeshu_wow64_ext_glInvalidateSubFramebuffer
#define wow64_ext_glIsNamedStringARB umeshu_wow64_ext_glIsNamedStringARB
#define wow64_ext_glIsSync umeshu_wow64_ext_glIsSync
#define wow64_ext_glLGPUNamedBufferSubDataNVX umeshu_wow64_ext_glLGPUNamedBufferSubDataNVX
#define wow64_ext_glLabelObjectEXT umeshu_wow64_ext_glLabelObjectEXT
#define wow64_ext_glLightModelxv umeshu_wow64_ext_glLightModelxv
#define wow64_ext_glLightModelxvOES umeshu_wow64_ext_glLightModelxvOES
#define wow64_ext_glLightxv umeshu_wow64_ext_glLightxv
#define wow64_ext_glLightxvOES umeshu_wow64_ext_glLightxvOES
#define wow64_ext_glListDrawCommandsStatesClientNV umeshu_wow64_ext_glListDrawCommandsStatesClientNV
#define wow64_ext_glListParameterfvSGIX umeshu_wow64_ext_glListParameterfvSGIX
#define wow64_ext_glListParameterivSGIX umeshu_wow64_ext_glListParameterivSGIX
#define wow64_ext_glLoadMatrixx umeshu_wow64_ext_glLoadMatrixx
#define wow64_ext_glLoadMatrixxOES umeshu_wow64_ext_glLoadMatrixxOES
#define wow64_ext_glLoadProgramNV umeshu_wow64_ext_glLoadProgramNV
#define wow64_ext_glLoadTransposeMatrixd umeshu_wow64_ext_glLoadTransposeMatrixd
#define wow64_ext_glLoadTransposeMatrixdARB umeshu_wow64_ext_glLoadTransposeMatrixdARB
#define wow64_ext_glLoadTransposeMatrixf umeshu_wow64_ext_glLoadTransposeMatrixf
#define wow64_ext_glLoadTransposeMatrixfARB umeshu_wow64_ext_glLoadTransposeMatrixfARB
#define wow64_ext_glLoadTransposeMatrixxOES umeshu_wow64_ext_glLoadTransposeMatrixxOES
#define wow64_ext_glMTexCoord2fvSGIS umeshu_wow64_ext_glMTexCoord2fvSGIS
#define wow64_ext_glMapBuffer umeshu_wow64_ext_glMapBuffer
#define wow64_ext_glMapBufferARB umeshu_wow64_ext_glMapBufferARB
#define wow64_ext_glMapBufferRange umeshu_wow64_ext_glMapBufferRange
#define wow64_ext_glMapControlPointsNV umeshu_wow64_ext_glMapControlPointsNV
#define wow64_ext_glMapNamedBuffer umeshu_wow64_ext_glMapNamedBuffer
#define wow64_ext_glMapNamedBufferEXT umeshu_wow64_ext_glMapNamedBufferEXT
#define wow64_ext_glMapNamedBufferRange umeshu_wow64_ext_glMapNamedBufferRange
#define wow64_ext_glMapNamedBufferRangeEXT umeshu_wow64_ext_glMapNamedBufferRangeEXT
#define wow64_ext_glMapObjectBufferATI umeshu_wow64_ext_glMapObjectBufferATI
#define wow64_ext_glMapParameterfvNV umeshu_wow64_ext_glMapParameterfvNV
#define wow64_ext_glMapParameterivNV umeshu_wow64_ext_glMapParameterivNV
#define wow64_ext_glMapTexture2DINTEL umeshu_wow64_ext_glMapTexture2DINTEL
#define wow64_ext_glMapVertexAttrib1dAPPLE umeshu_wow64_ext_glMapVertexAttrib1dAPPLE
#define wow64_ext_glMapVertexAttrib1fAPPLE umeshu_wow64_ext_glMapVertexAttrib1fAPPLE
#define wow64_ext_glMapVertexAttrib2dAPPLE umeshu_wow64_ext_glMapVertexAttrib2dAPPLE
#define wow64_ext_glMapVertexAttrib2fAPPLE umeshu_wow64_ext_glMapVertexAttrib2fAPPLE
#define wow64_ext_glMaterialxv umeshu_wow64_ext_glMaterialxv
#define wow64_ext_glMaterialxvOES umeshu_wow64_ext_glMaterialxvOES
#define wow64_ext_glMatrixIndexPointerARB umeshu_wow64_ext_glMatrixIndexPointerARB
#define wow64_ext_glMatrixIndexubvARB umeshu_wow64_ext_glMatrixIndexubvARB
#define wow64_ext_glMatrixIndexuivARB umeshu_wow64_ext_glMatrixIndexuivARB
#define wow64_ext_glMatrixIndexusvARB umeshu_wow64_ext_glMatrixIndexusvARB
#define wow64_ext_glMatrixLoad3x2fNV umeshu_wow64_ext_glMatrixLoad3x2fNV
#define wow64_ext_glMatrixLoad3x3fNV umeshu_wow64_ext_glMatrixLoad3x3fNV
#define wow64_ext_glMatrixLoadTranspose3x3fNV umeshu_wow64_ext_glMatrixLoadTranspose3x3fNV
#define wow64_ext_glMatrixLoadTransposedEXT umeshu_wow64_ext_glMatrixLoadTransposedEXT
#define wow64_ext_glMatrixLoadTransposefEXT umeshu_wow64_ext_glMatrixLoadTransposefEXT
#define wow64_ext_glMatrixLoaddEXT umeshu_wow64_ext_glMatrixLoaddEXT
#define wow64_ext_glMatrixLoadfEXT umeshu_wow64_ext_glMatrixLoadfEXT
#define wow64_ext_glMatrixMult3x2fNV umeshu_wow64_ext_glMatrixMult3x2fNV
#define wow64_ext_glMatrixMult3x3fNV umeshu_wow64_ext_glMatrixMult3x3fNV
#define wow64_ext_glMatrixMultTranspose3x3fNV umeshu_wow64_ext_glMatrixMultTranspose3x3fNV
#define wow64_ext_glMatrixMultTransposedEXT umeshu_wow64_ext_glMatrixMultTransposedEXT
#define wow64_ext_glMatrixMultTransposefEXT umeshu_wow64_ext_glMatrixMultTransposefEXT
#define wow64_ext_glMatrixMultdEXT umeshu_wow64_ext_glMatrixMultdEXT
#define wow64_ext_glMatrixMultfEXT umeshu_wow64_ext_glMatrixMultfEXT
#define wow64_ext_glMemoryObjectParameterivEXT umeshu_wow64_ext_glMemoryObjectParameterivEXT
#define wow64_ext_glMultMatrixx umeshu_wow64_ext_glMultMatrixx
#define wow64_ext_glMultMatrixxOES umeshu_wow64_ext_glMultMatrixxOES
#define wow64_ext_glMultTransposeMatrixd umeshu_wow64_ext_glMultTransposeMatrixd
#define wow64_ext_glMultTransposeMatrixdARB umeshu_wow64_ext_glMultTransposeMatrixdARB
#define wow64_ext_glMultTransposeMatrixf umeshu_wow64_ext_glMultTransposeMatrixf
#define wow64_ext_glMultTransposeMatrixfARB umeshu_wow64_ext_glMultTransposeMatrixfARB
#define wow64_ext_glMultTransposeMatrixxOES umeshu_wow64_ext_glMultTransposeMatrixxOES
#define wow64_ext_glMultiDrawArrays umeshu_wow64_ext_glMultiDrawArrays
#define wow64_ext_glMultiDrawArraysEXT umeshu_wow64_ext_glMultiDrawArraysEXT
#define wow64_ext_glMultiDrawArraysIndirect umeshu_wow64_ext_glMultiDrawArraysIndirect
#define wow64_ext_glMultiDrawArraysIndirectAMD umeshu_wow64_ext_glMultiDrawArraysIndirectAMD
#define wow64_ext_glMultiDrawArraysIndirectBindlessCountNV umeshu_wow64_ext_glMultiDrawArraysIndirectBindlessCountNV
#define wow64_ext_glMultiDrawArraysIndirectBindlessNV umeshu_wow64_ext_glMultiDrawArraysIndirectBindlessNV
#define wow64_ext_glMultiDrawArraysIndirectCount umeshu_wow64_ext_glMultiDrawArraysIndirectCount
#define wow64_ext_glMultiDrawArraysIndirectCountARB umeshu_wow64_ext_glMultiDrawArraysIndirectCountARB
#define wow64_ext_glMultiDrawElementArrayAPPLE umeshu_wow64_ext_glMultiDrawElementArrayAPPLE
#define wow64_ext_glMultiDrawElements umeshu_wow64_ext_glMultiDrawElements
#define wow64_ext_glMultiDrawElementsBaseVertex umeshu_wow64_ext_glMultiDrawElementsBaseVertex
#define wow64_ext_glMultiDrawElementsEXT umeshu_wow64_ext_glMultiDrawElementsEXT
#define wow64_ext_glMultiDrawElementsIndirect umeshu_wow64_ext_glMultiDrawElementsIndirect
#define wow64_ext_glMultiDrawElementsIndirectAMD umeshu_wow64_ext_glMultiDrawElementsIndirectAMD
#define wow64_ext_glMultiDrawElementsIndirectBindlessCountNV umeshu_wow64_ext_glMultiDrawElementsIndirectBindlessCountNV
#define wow64_ext_glMultiDrawElementsIndirectBindlessNV umeshu_wow64_ext_glMultiDrawElementsIndirectBindlessNV
#define wow64_ext_glMultiDrawElementsIndirectCount umeshu_wow64_ext_glMultiDrawElementsIndirectCount
#define wow64_ext_glMultiDrawElementsIndirectCountARB umeshu_wow64_ext_glMultiDrawElementsIndirectCountARB
#define wow64_ext_glMultiDrawRangeElementArrayAPPLE umeshu_wow64_ext_glMultiDrawRangeElementArrayAPPLE
#define wow64_ext_glMultiModeDrawArraysIBM umeshu_wow64_ext_glMultiModeDrawArraysIBM
#define wow64_ext_glMultiModeDrawElementsIBM umeshu_wow64_ext_glMultiModeDrawElementsIBM
#define wow64_ext_glMultiTexCoord1bvOES umeshu_wow64_ext_glMultiTexCoord1bvOES
#define wow64_ext_glMultiTexCoord1dv umeshu_wow64_ext_glMultiTexCoord1dv
#define wow64_ext_glMultiTexCoord1dvARB umeshu_wow64_ext_glMultiTexCoord1dvARB
#define wow64_ext_glMultiTexCoord1dvSGIS umeshu_wow64_ext_glMultiTexCoord1dvSGIS
#define wow64_ext_glMultiTexCoord1fv umeshu_wow64_ext_glMultiTexCoord1fv
#define wow64_ext_glMultiTexCoord1fvARB umeshu_wow64_ext_glMultiTexCoord1fvARB
#define wow64_ext_glMultiTexCoord1fvSGIS umeshu_wow64_ext_glMultiTexCoord1fvSGIS
#define wow64_ext_glMultiTexCoord1hvNV umeshu_wow64_ext_glMultiTexCoord1hvNV
#define wow64_ext_glMultiTexCoord1iv umeshu_wow64_ext_glMultiTexCoord1iv
#define wow64_ext_glMultiTexCoord1ivARB umeshu_wow64_ext_glMultiTexCoord1ivARB
#define wow64_ext_glMultiTexCoord1ivSGIS umeshu_wow64_ext_glMultiTexCoord1ivSGIS
#define wow64_ext_glMultiTexCoord1sv umeshu_wow64_ext_glMultiTexCoord1sv
#define wow64_ext_glMultiTexCoord1svARB umeshu_wow64_ext_glMultiTexCoord1svARB
#define wow64_ext_glMultiTexCoord1svSGIS umeshu_wow64_ext_glMultiTexCoord1svSGIS
#define wow64_ext_glMultiTexCoord1xvOES umeshu_wow64_ext_glMultiTexCoord1xvOES
#define wow64_ext_glMultiTexCoord2bvOES umeshu_wow64_ext_glMultiTexCoord2bvOES
#define wow64_ext_glMultiTexCoord2dv umeshu_wow64_ext_glMultiTexCoord2dv
#define wow64_ext_glMultiTexCoord2dvARB umeshu_wow64_ext_glMultiTexCoord2dvARB
#define wow64_ext_glMultiTexCoord2dvSGIS umeshu_wow64_ext_glMultiTexCoord2dvSGIS
#define wow64_ext_glMultiTexCoord2fv umeshu_wow64_ext_glMultiTexCoord2fv
#define wow64_ext_glMultiTexCoord2fvARB umeshu_wow64_ext_glMultiTexCoord2fvARB
#define wow64_ext_glMultiTexCoord2fvSGIS umeshu_wow64_ext_glMultiTexCoord2fvSGIS
#define wow64_ext_glMultiTexCoord2hvNV umeshu_wow64_ext_glMultiTexCoord2hvNV
#define wow64_ext_glMultiTexCoord2iv umeshu_wow64_ext_glMultiTexCoord2iv
#define wow64_ext_glMultiTexCoord2ivARB umeshu_wow64_ext_glMultiTexCoord2ivARB
#define wow64_ext_glMultiTexCoord2ivSGIS umeshu_wow64_ext_glMultiTexCoord2ivSGIS
#define wow64_ext_glMultiTexCoord2sv umeshu_wow64_ext_glMultiTexCoord2sv
#define wow64_ext_glMultiTexCoord2svARB umeshu_wow64_ext_glMultiTexCoord2svARB
#define wow64_ext_glMultiTexCoord2svSGIS umeshu_wow64_ext_glMultiTexCoord2svSGIS
#define wow64_ext_glMultiTexCoord2xvOES umeshu_wow64_ext_glMultiTexCoord2xvOES
#define wow64_ext_glMultiTexCoord3bvOES umeshu_wow64_ext_glMultiTexCoord3bvOES
#define wow64_ext_glMultiTexCoord3dv umeshu_wow64_ext_glMultiTexCoord3dv
#define wow64_ext_glMultiTexCoord3dvARB umeshu_wow64_ext_glMultiTexCoord3dvARB
#define wow64_ext_glMultiTexCoord3dvSGIS umeshu_wow64_ext_glMultiTexCoord3dvSGIS
#define wow64_ext_glMultiTexCoord3fv umeshu_wow64_ext_glMultiTexCoord3fv
#define wow64_ext_glMultiTexCoord3fvARB umeshu_wow64_ext_glMultiTexCoord3fvARB
#define wow64_ext_glMultiTexCoord3fvSGIS umeshu_wow64_ext_glMultiTexCoord3fvSGIS
#define wow64_ext_glMultiTexCoord3hvNV umeshu_wow64_ext_glMultiTexCoord3hvNV
#define wow64_ext_glMultiTexCoord3iv umeshu_wow64_ext_glMultiTexCoord3iv
#define wow64_ext_glMultiTexCoord3ivARB umeshu_wow64_ext_glMultiTexCoord3ivARB
#define wow64_ext_glMultiTexCoord3ivSGIS umeshu_wow64_ext_glMultiTexCoord3ivSGIS
#define wow64_ext_glMultiTexCoord3sv umeshu_wow64_ext_glMultiTexCoord3sv
#define wow64_ext_glMultiTexCoord3svARB umeshu_wow64_ext_glMultiTexCoord3svARB
#define wow64_ext_glMultiTexCoord3svSGIS umeshu_wow64_ext_glMultiTexCoord3svSGIS
#define wow64_ext_glMultiTexCoord3xvOES umeshu_wow64_ext_glMultiTexCoord3xvOES
#define wow64_ext_glMultiTexCoord4bvOES umeshu_wow64_ext_glMultiTexCoord4bvOES
#define wow64_ext_glMultiTexCoord4dv umeshu_wow64_ext_glMultiTexCoord4dv
#define wow64_ext_glMultiTexCoord4dvARB umeshu_wow64_ext_glMultiTexCoord4dvARB
#define wow64_ext_glMultiTexCoord4dvSGIS umeshu_wow64_ext_glMultiTexCoord4dvSGIS
#define wow64_ext_glMultiTexCoord4fv umeshu_wow64_ext_glMultiTexCoord4fv
#define wow64_ext_glMultiTexCoord4fvARB umeshu_wow64_ext_glMultiTexCoord4fvARB
#define wow64_ext_glMultiTexCoord4fvSGIS umeshu_wow64_ext_glMultiTexCoord4fvSGIS
#define wow64_ext_glMultiTexCoord4hvNV umeshu_wow64_ext_glMultiTexCoord4hvNV
#define wow64_ext_glMultiTexCoord4iv umeshu_wow64_ext_glMultiTexCoord4iv
#define wow64_ext_glMultiTexCoord4ivARB umeshu_wow64_ext_glMultiTexCoord4ivARB
#define wow64_ext_glMultiTexCoord4ivSGIS umeshu_wow64_ext_glMultiTexCoord4ivSGIS
#define wow64_ext_glMultiTexCoord4sv umeshu_wow64_ext_glMultiTexCoord4sv
#define wow64_ext_glMultiTexCoord4svARB umeshu_wow64_ext_glMultiTexCoord4svARB
#define wow64_ext_glMultiTexCoord4svSGIS umeshu_wow64_ext_glMultiTexCoord4svSGIS
#define wow64_ext_glMultiTexCoord4xvOES umeshu_wow64_ext_glMultiTexCoord4xvOES
#define wow64_ext_glMultiTexCoordP1uiv umeshu_wow64_ext_glMultiTexCoordP1uiv
#define wow64_ext_glMultiTexCoordP2uiv umeshu_wow64_ext_glMultiTexCoordP2uiv
#define wow64_ext_glMultiTexCoordP3uiv umeshu_wow64_ext_glMultiTexCoordP3uiv
#define wow64_ext_glMultiTexCoordP4uiv umeshu_wow64_ext_glMultiTexCoordP4uiv
#define wow64_ext_glMultiTexCoordPointerEXT umeshu_wow64_ext_glMultiTexCoordPointerEXT
#define wow64_ext_glMultiTexCoordPointerSGIS umeshu_wow64_ext_glMultiTexCoordPointerSGIS
#define wow64_ext_glMultiTexEnvfvEXT umeshu_wow64_ext_glMultiTexEnvfvEXT
#define wow64_ext_glMultiTexEnvivEXT umeshu_wow64_ext_glMultiTexEnvivEXT
#define wow64_ext_glMultiTexGendvEXT umeshu_wow64_ext_glMultiTexGendvEXT
#define wow64_ext_glMultiTexGenfvEXT umeshu_wow64_ext_glMultiTexGenfvEXT
#define wow64_ext_glMultiTexGenivEXT umeshu_wow64_ext_glMultiTexGenivEXT
#define wow64_ext_glMultiTexImage1DEXT umeshu_wow64_ext_glMultiTexImage1DEXT
#define wow64_ext_glMultiTexImage2DEXT umeshu_wow64_ext_glMultiTexImage2DEXT
#define wow64_ext_glMultiTexImage3DEXT umeshu_wow64_ext_glMultiTexImage3DEXT
#define wow64_ext_glMultiTexParameterIivEXT umeshu_wow64_ext_glMultiTexParameterIivEXT
#define wow64_ext_glMultiTexParameterIuivEXT umeshu_wow64_ext_glMultiTexParameterIuivEXT
#define wow64_ext_glMultiTexParameterfvEXT umeshu_wow64_ext_glMultiTexParameterfvEXT
#define wow64_ext_glMultiTexParameterivEXT umeshu_wow64_ext_glMultiTexParameterivEXT
#define wow64_ext_glMultiTexSubImage1DEXT umeshu_wow64_ext_glMultiTexSubImage1DEXT
#define wow64_ext_glMultiTexSubImage2DEXT umeshu_wow64_ext_glMultiTexSubImage2DEXT
#define wow64_ext_glMultiTexSubImage3DEXT umeshu_wow64_ext_glMultiTexSubImage3DEXT
#define wow64_ext_glMulticastBufferSubDataNV umeshu_wow64_ext_glMulticastBufferSubDataNV
#define wow64_ext_glMulticastFramebufferSampleLocationsfvNV umeshu_wow64_ext_glMulticastFramebufferSampleLocationsfvNV
#define wow64_ext_glMulticastGetQueryObjecti64vNV umeshu_wow64_ext_glMulticastGetQueryObjecti64vNV
#define wow64_ext_glMulticastGetQueryObjectivNV umeshu_wow64_ext_glMulticastGetQueryObjectivNV
#define wow64_ext_glMulticastGetQueryObjectui64vNV umeshu_wow64_ext_glMulticastGetQueryObjectui64vNV
#define wow64_ext_glMulticastGetQueryObjectuivNV umeshu_wow64_ext_glMulticastGetQueryObjectuivNV
#define wow64_ext_glMulticastScissorArrayvNVX umeshu_wow64_ext_glMulticastScissorArrayvNVX
#define wow64_ext_glMulticastViewportArrayvNVX umeshu_wow64_ext_glMulticastViewportArrayvNVX
#define wow64_ext_glNamedBufferData umeshu_wow64_ext_glNamedBufferData
#define wow64_ext_glNamedBufferDataEXT umeshu_wow64_ext_glNamedBufferDataEXT
#define wow64_ext_glNamedBufferStorage umeshu_wow64_ext_glNamedBufferStorage
#define wow64_ext_glNamedBufferStorageEXT umeshu_wow64_ext_glNamedBufferStorageEXT
#define wow64_ext_glNamedBufferSubData umeshu_wow64_ext_glNamedBufferSubData
#define wow64_ext_glNamedBufferSubDataEXT umeshu_wow64_ext_glNamedBufferSubDataEXT
#define wow64_ext_glNamedFramebufferDrawBuffers umeshu_wow64_ext_glNamedFramebufferDrawBuffers
#define wow64_ext_glNamedFramebufferSampleLocationsfvARB umeshu_wow64_ext_glNamedFramebufferSampleLocationsfvARB
#define wow64_ext_glNamedFramebufferSampleLocationsfvNV umeshu_wow64_ext_glNamedFramebufferSampleLocationsfvNV
#define wow64_ext_glNamedFramebufferSamplePositionsfvAMD umeshu_wow64_ext_glNamedFramebufferSamplePositionsfvAMD
#define wow64_ext_glNamedProgramLocalParameter4dvEXT umeshu_wow64_ext_glNamedProgramLocalParameter4dvEXT
#define wow64_ext_glNamedProgramLocalParameter4fvEXT umeshu_wow64_ext_glNamedProgramLocalParameter4fvEXT
#define wow64_ext_glNamedProgramLocalParameterI4ivEXT umeshu_wow64_ext_glNamedProgramLocalParameterI4ivEXT
#define wow64_ext_glNamedProgramLocalParameterI4uivEXT umeshu_wow64_ext_glNamedProgramLocalParameterI4uivEXT
#define wow64_ext_glNamedProgramLocalParameters4fvEXT umeshu_wow64_ext_glNamedProgramLocalParameters4fvEXT
#define wow64_ext_glNamedProgramLocalParametersI4ivEXT umeshu_wow64_ext_glNamedProgramLocalParametersI4ivEXT
#define wow64_ext_glNamedProgramLocalParametersI4uivEXT umeshu_wow64_ext_glNamedProgramLocalParametersI4uivEXT
#define wow64_ext_glNamedProgramStringEXT umeshu_wow64_ext_glNamedProgramStringEXT
#define wow64_ext_glNamedStringARB umeshu_wow64_ext_glNamedStringARB
#define wow64_ext_glNewObjectBufferATI umeshu_wow64_ext_glNewObjectBufferATI
#define wow64_ext_glNormal3fVertex3fvSUN umeshu_wow64_ext_glNormal3fVertex3fvSUN
#define wow64_ext_glNormal3hvNV umeshu_wow64_ext_glNormal3hvNV
#define wow64_ext_glNormal3xvOES umeshu_wow64_ext_glNormal3xvOES
#define wow64_ext_glNormalP3uiv umeshu_wow64_ext_glNormalP3uiv
#define wow64_ext_glNormalPointerEXT umeshu_wow64_ext_glNormalPointerEXT
#define wow64_ext_glNormalPointerListIBM umeshu_wow64_ext_glNormalPointerListIBM
#define wow64_ext_glNormalPointervINTEL umeshu_wow64_ext_glNormalPointervINTEL
#define wow64_ext_glNormalStream3bvATI umeshu_wow64_ext_glNormalStream3bvATI
#define wow64_ext_glNormalStream3dvATI umeshu_wow64_ext_glNormalStream3dvATI
#define wow64_ext_glNormalStream3fvATI umeshu_wow64_ext_glNormalStream3fvATI
#define wow64_ext_glNormalStream3ivATI umeshu_wow64_ext_glNormalStream3ivATI
#define wow64_ext_glNormalStream3svATI umeshu_wow64_ext_glNormalStream3svATI
#define wow64_ext_glObjectLabel umeshu_wow64_ext_glObjectLabel
#define wow64_ext_glObjectPtrLabel umeshu_wow64_ext_glObjectPtrLabel
#define wow64_ext_glPatchParameterfv umeshu_wow64_ext_glPatchParameterfv
#define wow64_ext_glPathColorGenNV umeshu_wow64_ext_glPathColorGenNV
#define wow64_ext_glPathCommandsNV umeshu_wow64_ext_glPathCommandsNV
#define wow64_ext_glPathCoordsNV umeshu_wow64_ext_glPathCoordsNV
#define wow64_ext_glPathDashArrayNV umeshu_wow64_ext_glPathDashArrayNV
#define wow64_ext_glPathGlyphIndexArrayNV umeshu_wow64_ext_glPathGlyphIndexArrayNV
#define wow64_ext_glPathGlyphIndexRangeNV umeshu_wow64_ext_glPathGlyphIndexRangeNV
#define wow64_ext_glPathGlyphRangeNV umeshu_wow64_ext_glPathGlyphRangeNV
#define wow64_ext_glPathGlyphsNV umeshu_wow64_ext_glPathGlyphsNV
#define wow64_ext_glPathMemoryGlyphIndexArrayNV umeshu_wow64_ext_glPathMemoryGlyphIndexArrayNV
#define wow64_ext_glPathParameterfvNV umeshu_wow64_ext_glPathParameterfvNV
#define wow64_ext_glPathParameterivNV umeshu_wow64_ext_glPathParameterivNV
#define wow64_ext_glPathStringNV umeshu_wow64_ext_glPathStringNV
#define wow64_ext_glPathSubCommandsNV umeshu_wow64_ext_glPathSubCommandsNV
#define wow64_ext_glPathSubCoordsNV umeshu_wow64_ext_glPathSubCoordsNV
#define wow64_ext_glPathTexGenNV umeshu_wow64_ext_glPathTexGenNV
#define wow64_ext_glPixelDataRangeNV umeshu_wow64_ext_glPixelDataRangeNV
#define wow64_ext_glPixelMapx umeshu_wow64_ext_glPixelMapx
#define wow64_ext_glPixelTexGenParameterfvSGIS umeshu_wow64_ext_glPixelTexGenParameterfvSGIS
#define wow64_ext_glPixelTexGenParameterivSGIS umeshu_wow64_ext_glPixelTexGenParameterivSGIS
#define wow64_ext_glPixelTransformParameterfvEXT umeshu_wow64_ext_glPixelTransformParameterfvEXT
#define wow64_ext_glPixelTransformParameterivEXT umeshu_wow64_ext_glPixelTransformParameterivEXT
#define wow64_ext_glPointAlongPathNV umeshu_wow64_ext_glPointAlongPathNV
#define wow64_ext_glPointParameterfv umeshu_wow64_ext_glPointParameterfv
#define wow64_ext_glPointParameterfvARB umeshu_wow64_ext_glPointParameterfvARB
#define wow64_ext_glPointParameterfvEXT umeshu_wow64_ext_glPointParameterfvEXT
#define wow64_ext_glPointParameterfvSGIS umeshu_wow64_ext_glPointParameterfvSGIS
#define wow64_ext_glPointParameteriv umeshu_wow64_ext_glPointParameteriv
#define wow64_ext_glPointParameterivNV umeshu_wow64_ext_glPointParameterivNV
#define wow64_ext_glPointParameterxv umeshu_wow64_ext_glPointParameterxv
#define wow64_ext_glPointParameterxvOES umeshu_wow64_ext_glPointParameterxvOES
#define wow64_ext_glPollAsyncSGIX umeshu_wow64_ext_glPollAsyncSGIX
#define wow64_ext_glPollInstrumentsSGIX umeshu_wow64_ext_glPollInstrumentsSGIX
#define wow64_ext_glPrioritizeTexturesEXT umeshu_wow64_ext_glPrioritizeTexturesEXT
#define wow64_ext_glPrioritizeTexturesxOES umeshu_wow64_ext_glPrioritizeTexturesxOES
#define wow64_ext_glProgramBinary umeshu_wow64_ext_glProgramBinary
#define wow64_ext_glProgramBufferParametersIivNV umeshu_wow64_ext_glProgramBufferParametersIivNV
#define wow64_ext_glProgramBufferParametersIuivNV umeshu_wow64_ext_glProgramBufferParametersIuivNV
#define wow64_ext_glProgramBufferParametersfvNV umeshu_wow64_ext_glProgramBufferParametersfvNV
#define wow64_ext_glProgramEnvParameter4dvARB umeshu_wow64_ext_glProgramEnvParameter4dvARB
#define wow64_ext_glProgramEnvParameter4fvARB umeshu_wow64_ext_glProgramEnvParameter4fvARB
#define wow64_ext_glProgramEnvParameterI4ivNV umeshu_wow64_ext_glProgramEnvParameterI4ivNV
#define wow64_ext_glProgramEnvParameterI4uivNV umeshu_wow64_ext_glProgramEnvParameterI4uivNV
#define wow64_ext_glProgramEnvParameters4fvEXT umeshu_wow64_ext_glProgramEnvParameters4fvEXT
#define wow64_ext_glProgramEnvParametersI4ivNV umeshu_wow64_ext_glProgramEnvParametersI4ivNV
#define wow64_ext_glProgramEnvParametersI4uivNV umeshu_wow64_ext_glProgramEnvParametersI4uivNV
#define wow64_ext_glProgramLocalParameter4dvARB umeshu_wow64_ext_glProgramLocalParameter4dvARB
#define wow64_ext_glProgramLocalParameter4fvARB umeshu_wow64_ext_glProgramLocalParameter4fvARB
#define wow64_ext_glProgramLocalParameterI4ivNV umeshu_wow64_ext_glProgramLocalParameterI4ivNV
#define wow64_ext_glProgramLocalParameterI4uivNV umeshu_wow64_ext_glProgramLocalParameterI4uivNV
#define wow64_ext_glProgramLocalParameters4fvEXT umeshu_wow64_ext_glProgramLocalParameters4fvEXT
#define wow64_ext_glProgramLocalParametersI4ivNV umeshu_wow64_ext_glProgramLocalParametersI4ivNV
#define wow64_ext_glProgramLocalParametersI4uivNV umeshu_wow64_ext_glProgramLocalParametersI4uivNV
#define wow64_ext_glProgramNamedParameter4dNV umeshu_wow64_ext_glProgramNamedParameter4dNV
#define wow64_ext_glProgramNamedParameter4dvNV umeshu_wow64_ext_glProgramNamedParameter4dvNV
#define wow64_ext_glProgramNamedParameter4fNV umeshu_wow64_ext_glProgramNamedParameter4fNV
#define wow64_ext_glProgramNamedParameter4fvNV umeshu_wow64_ext_glProgramNamedParameter4fvNV
#define wow64_ext_glProgramParameter4dvNV umeshu_wow64_ext_glProgramParameter4dvNV
#define wow64_ext_glProgramParameter4fvNV umeshu_wow64_ext_glProgramParameter4fvNV
#define wow64_ext_glProgramParameters4dvNV umeshu_wow64_ext_glProgramParameters4dvNV
#define wow64_ext_glProgramParameters4fvNV umeshu_wow64_ext_glProgramParameters4fvNV
#define wow64_ext_glProgramPathFragmentInputGenNV umeshu_wow64_ext_glProgramPathFragmentInputGenNV
#define wow64_ext_glProgramStringARB umeshu_wow64_ext_glProgramStringARB
#define wow64_ext_glProgramSubroutineParametersuivNV umeshu_wow64_ext_glProgramSubroutineParametersuivNV
#define wow64_ext_glProgramUniform1dv umeshu_wow64_ext_glProgramUniform1dv
#define wow64_ext_glProgramUniform1dvEXT umeshu_wow64_ext_glProgramUniform1dvEXT
#define wow64_ext_glProgramUniform1fv umeshu_wow64_ext_glProgramUniform1fv
#define wow64_ext_glProgramUniform1fvEXT umeshu_wow64_ext_glProgramUniform1fvEXT
#define wow64_ext_glProgramUniform1i64vARB umeshu_wow64_ext_glProgramUniform1i64vARB
#define wow64_ext_glProgramUniform1i64vNV umeshu_wow64_ext_glProgramUniform1i64vNV
#define wow64_ext_glProgramUniform1iv umeshu_wow64_ext_glProgramUniform1iv
#define wow64_ext_glProgramUniform1ivEXT umeshu_wow64_ext_glProgramUniform1ivEXT
#define wow64_ext_glProgramUniform1ui64vARB umeshu_wow64_ext_glProgramUniform1ui64vARB
#define wow64_ext_glProgramUniform1ui64vNV umeshu_wow64_ext_glProgramUniform1ui64vNV
#define wow64_ext_glProgramUniform1uiv umeshu_wow64_ext_glProgramUniform1uiv
#define wow64_ext_glProgramUniform1uivEXT umeshu_wow64_ext_glProgramUniform1uivEXT
#define wow64_ext_glProgramUniform2dv umeshu_wow64_ext_glProgramUniform2dv
#define wow64_ext_glProgramUniform2dvEXT umeshu_wow64_ext_glProgramUniform2dvEXT
#define wow64_ext_glProgramUniform2fv umeshu_wow64_ext_glProgramUniform2fv
#define wow64_ext_glProgramUniform2fvEXT umeshu_wow64_ext_glProgramUniform2fvEXT
#define wow64_ext_glProgramUniform2i64vARB umeshu_wow64_ext_glProgramUniform2i64vARB
#define wow64_ext_glProgramUniform2i64vNV umeshu_wow64_ext_glProgramUniform2i64vNV
#define wow64_ext_glProgramUniform2iv umeshu_wow64_ext_glProgramUniform2iv
#define wow64_ext_glProgramUniform2ivEXT umeshu_wow64_ext_glProgramUniform2ivEXT
#define wow64_ext_glProgramUniform2ui64vARB umeshu_wow64_ext_glProgramUniform2ui64vARB
#define wow64_ext_glProgramUniform2ui64vNV umeshu_wow64_ext_glProgramUniform2ui64vNV
#define wow64_ext_glProgramUniform2uiv umeshu_wow64_ext_glProgramUniform2uiv
#define wow64_ext_glProgramUniform2uivEXT umeshu_wow64_ext_glProgramUniform2uivEXT
#define wow64_ext_glProgramUniform3dv umeshu_wow64_ext_glProgramUniform3dv
#define wow64_ext_glProgramUniform3dvEXT umeshu_wow64_ext_glProgramUniform3dvEXT
#define wow64_ext_glProgramUniform3fv umeshu_wow64_ext_glProgramUniform3fv
#define wow64_ext_glProgramUniform3fvEXT umeshu_wow64_ext_glProgramUniform3fvEXT
#define wow64_ext_glProgramUniform3i64vARB umeshu_wow64_ext_glProgramUniform3i64vARB
#define wow64_ext_glProgramUniform3i64vNV umeshu_wow64_ext_glProgramUniform3i64vNV
#define wow64_ext_glProgramUniform3iv umeshu_wow64_ext_glProgramUniform3iv
#define wow64_ext_glProgramUniform3ivEXT umeshu_wow64_ext_glProgramUniform3ivEXT
#define wow64_ext_glProgramUniform3ui64vARB umeshu_wow64_ext_glProgramUniform3ui64vARB
#define wow64_ext_glProgramUniform3ui64vNV umeshu_wow64_ext_glProgramUniform3ui64vNV
#define wow64_ext_glProgramUniform3uiv umeshu_wow64_ext_glProgramUniform3uiv
#define wow64_ext_glProgramUniform3uivEXT umeshu_wow64_ext_glProgramUniform3uivEXT
#define wow64_ext_glProgramUniform4dv umeshu_wow64_ext_glProgramUniform4dv
#define wow64_ext_glProgramUniform4dvEXT umeshu_wow64_ext_glProgramUniform4dvEXT
#define wow64_ext_glProgramUniform4fv umeshu_wow64_ext_glProgramUniform4fv
#define wow64_ext_glProgramUniform4fvEXT umeshu_wow64_ext_glProgramUniform4fvEXT
#define wow64_ext_glProgramUniform4i64vARB umeshu_wow64_ext_glProgramUniform4i64vARB
#define wow64_ext_glProgramUniform4i64vNV umeshu_wow64_ext_glProgramUniform4i64vNV
#define wow64_ext_glProgramUniform4iv umeshu_wow64_ext_glProgramUniform4iv
#define wow64_ext_glProgramUniform4ivEXT umeshu_wow64_ext_glProgramUniform4ivEXT
#define wow64_ext_glProgramUniform4ui64vARB umeshu_wow64_ext_glProgramUniform4ui64vARB
#define wow64_ext_glProgramUniform4ui64vNV umeshu_wow64_ext_glProgramUniform4ui64vNV
#define wow64_ext_glProgramUniform4uiv umeshu_wow64_ext_glProgramUniform4uiv
#define wow64_ext_glProgramUniform4uivEXT umeshu_wow64_ext_glProgramUniform4uivEXT
#define wow64_ext_glProgramUniformHandleui64vARB umeshu_wow64_ext_glProgramUniformHandleui64vARB
#define wow64_ext_glProgramUniformHandleui64vNV umeshu_wow64_ext_glProgramUniformHandleui64vNV
#define wow64_ext_glProgramUniformMatrix2dv umeshu_wow64_ext_glProgramUniformMatrix2dv
#define wow64_ext_glProgramUniformMatrix2dvEXT umeshu_wow64_ext_glProgramUniformMatrix2dvEXT
#define wow64_ext_glProgramUniformMatrix2fv umeshu_wow64_ext_glProgramUniformMatrix2fv
#define wow64_ext_glProgramUniformMatrix2fvEXT umeshu_wow64_ext_glProgramUniformMatrix2fvEXT
#define wow64_ext_glProgramUniformMatrix2x3dv umeshu_wow64_ext_glProgramUniformMatrix2x3dv
#define wow64_ext_glProgramUniformMatrix2x3dvEXT umeshu_wow64_ext_glProgramUniformMatrix2x3dvEXT
#define wow64_ext_glProgramUniformMatrix2x3fv umeshu_wow64_ext_glProgramUniformMatrix2x3fv
#define wow64_ext_glProgramUniformMatrix2x3fvEXT umeshu_wow64_ext_glProgramUniformMatrix2x3fvEXT
#define wow64_ext_glProgramUniformMatrix2x4dv umeshu_wow64_ext_glProgramUniformMatrix2x4dv
#define wow64_ext_glProgramUniformMatrix2x4dvEXT umeshu_wow64_ext_glProgramUniformMatrix2x4dvEXT
#define wow64_ext_glProgramUniformMatrix2x4fv umeshu_wow64_ext_glProgramUniformMatrix2x4fv
#define wow64_ext_glProgramUniformMatrix2x4fvEXT umeshu_wow64_ext_glProgramUniformMatrix2x4fvEXT
#define wow64_ext_glProgramUniformMatrix3dv umeshu_wow64_ext_glProgramUniformMatrix3dv
#define wow64_ext_glProgramUniformMatrix3dvEXT umeshu_wow64_ext_glProgramUniformMatrix3dvEXT
#define wow64_ext_glProgramUniformMatrix3fv umeshu_wow64_ext_glProgramUniformMatrix3fv
#define wow64_ext_glProgramUniformMatrix3fvEXT umeshu_wow64_ext_glProgramUniformMatrix3fvEXT
#define wow64_ext_glProgramUniformMatrix3x2dv umeshu_wow64_ext_glProgramUniformMatrix3x2dv
#define wow64_ext_glProgramUniformMatrix3x2dvEXT umeshu_wow64_ext_glProgramUniformMatrix3x2dvEXT
#define wow64_ext_glProgramUniformMatrix3x2fv umeshu_wow64_ext_glProgramUniformMatrix3x2fv
#define wow64_ext_glProgramUniformMatrix3x2fvEXT umeshu_wow64_ext_glProgramUniformMatrix3x2fvEXT
#define wow64_ext_glProgramUniformMatrix3x4dv umeshu_wow64_ext_glProgramUniformMatrix3x4dv
#define wow64_ext_glProgramUniformMatrix3x4dvEXT umeshu_wow64_ext_glProgramUniformMatrix3x4dvEXT
#define wow64_ext_glProgramUniformMatrix3x4fv umeshu_wow64_ext_glProgramUniformMatrix3x4fv
#define wow64_ext_glProgramUniformMatrix3x4fvEXT umeshu_wow64_ext_glProgramUniformMatrix3x4fvEXT
#define wow64_ext_glProgramUniformMatrix4dv umeshu_wow64_ext_glProgramUniformMatrix4dv
#define wow64_ext_glProgramUniformMatrix4dvEXT umeshu_wow64_ext_glProgramUniformMatrix4dvEXT
#define wow64_ext_glProgramUniformMatrix4fv umeshu_wow64_ext_glProgramUniformMatrix4fv
#define wow64_ext_glProgramUniformMatrix4fvEXT umeshu_wow64_ext_glProgramUniformMatrix4fvEXT
#define wow64_ext_glProgramUniformMatrix4x2dv umeshu_wow64_ext_glProgramUniformMatrix4x2dv
#define wow64_ext_glProgramUniformMatrix4x2dvEXT umeshu_wow64_ext_glProgramUniformMatrix4x2dvEXT
#define wow64_ext_glProgramUniformMatrix4x2fv umeshu_wow64_ext_glProgramUniformMatrix4x2fv
#define wow64_ext_glProgramUniformMatrix4x2fvEXT umeshu_wow64_ext_glProgramUniformMatrix4x2fvEXT
#define wow64_ext_glProgramUniformMatrix4x3dv umeshu_wow64_ext_glProgramUniformMatrix4x3dv
#define wow64_ext_glProgramUniformMatrix4x3dvEXT umeshu_wow64_ext_glProgramUniformMatrix4x3dvEXT
#define wow64_ext_glProgramUniformMatrix4x3fv umeshu_wow64_ext_glProgramUniformMatrix4x3fv
#define wow64_ext_glProgramUniformMatrix4x3fvEXT umeshu_wow64_ext_glProgramUniformMatrix4x3fvEXT
#define wow64_ext_glProgramUniformui64vNV umeshu_wow64_ext_glProgramUniformui64vNV
#define wow64_ext_glPushDebugGroup umeshu_wow64_ext_glPushDebugGroup
#define wow64_ext_glPushGroupMarkerEXT umeshu_wow64_ext_glPushGroupMarkerEXT
#define wow64_ext_glQueryMatrixxOES umeshu_wow64_ext_glQueryMatrixxOES
#define wow64_ext_glQueryResourceNV umeshu_wow64_ext_glQueryResourceNV
#define wow64_ext_glQueryResourceTagNV umeshu_wow64_ext_glQueryResourceTagNV
#define wow64_ext_glRasterPos2xvOES umeshu_wow64_ext_glRasterPos2xvOES
#define wow64_ext_glRasterPos3xvOES umeshu_wow64_ext_glRasterPos3xvOES
#define wow64_ext_glRasterPos4xvOES umeshu_wow64_ext_glRasterPos4xvOES
#define wow64_ext_glReadnPixels umeshu_wow64_ext_glReadnPixels
#define wow64_ext_glReadnPixelsARB umeshu_wow64_ext_glReadnPixelsARB
#define wow64_ext_glRectxvOES umeshu_wow64_ext_glRectxvOES
#define wow64_ext_glReferencePlaneSGIX umeshu_wow64_ext_glReferencePlaneSGIX
#define wow64_ext_glReplacementCodePointerSUN umeshu_wow64_ext_glReplacementCodePointerSUN
#define wow64_ext_glReplacementCodeubvSUN umeshu_wow64_ext_glReplacementCodeubvSUN
#define wow64_ext_glReplacementCodeuiColor3fVertex3fvSUN umeshu_wow64_ext_glReplacementCodeuiColor3fVertex3fvSUN
#define wow64_ext_glReplacementCodeuiColor4fNormal3fVertex3fvSUN umeshu_wow64_ext_glReplacementCodeuiColor4fNormal3fVertex3fvSUN
#define wow64_ext_glReplacementCodeuiColor4ubVertex3fvSUN umeshu_wow64_ext_glReplacementCodeuiColor4ubVertex3fvSUN
#define wow64_ext_glReplacementCodeuiNormal3fVertex3fvSUN umeshu_wow64_ext_glReplacementCodeuiNormal3fVertex3fvSUN
#define wow64_ext_glReplacementCodeuiTexCoord2fColor4fNormal3fVertex3fvSUN umeshu_wow64_ext_glReplacementCodeuiTexCoord2fColor4fNormal3fVertex3fvSUN
#define wow64_ext_glReplacementCodeuiTexCoord2fNormal3fVertex3fvSUN umeshu_wow64_ext_glReplacementCodeuiTexCoord2fNormal3fVertex3fvSUN
#define wow64_ext_glReplacementCodeuiTexCoord2fVertex3fvSUN umeshu_wow64_ext_glReplacementCodeuiTexCoord2fVertex3fvSUN
#define wow64_ext_glReplacementCodeuiVertex3fvSUN umeshu_wow64_ext_glReplacementCodeuiVertex3fvSUN
#define wow64_ext_glReplacementCodeuivSUN umeshu_wow64_ext_glReplacementCodeuivSUN
#define wow64_ext_glReplacementCodeusvSUN umeshu_wow64_ext_glReplacementCodeusvSUN
#define wow64_ext_glRequestResidentProgramsNV umeshu_wow64_ext_glRequestResidentProgramsNV
#define wow64_ext_glSamplerParameterIiv umeshu_wow64_ext_glSamplerParameterIiv
#define wow64_ext_glSamplerParameterIuiv umeshu_wow64_ext_glSamplerParameterIuiv
#define wow64_ext_glSamplerParameterfv umeshu_wow64_ext_glSamplerParameterfv
#define wow64_ext_glSamplerParameteriv umeshu_wow64_ext_glSamplerParameteriv
#define wow64_ext_glScissorArrayv umeshu_wow64_ext_glScissorArrayv
#define wow64_ext_glScissorExclusiveArrayvNV umeshu_wow64_ext_glScissorExclusiveArrayvNV
#define wow64_ext_glScissorIndexedv umeshu_wow64_ext_glScissorIndexedv
#define wow64_ext_glSecondaryColor3bv umeshu_wow64_ext_glSecondaryColor3bv
#define wow64_ext_glSecondaryColor3bvEXT umeshu_wow64_ext_glSecondaryColor3bvEXT
#define wow64_ext_glSecondaryColor3dv umeshu_wow64_ext_glSecondaryColor3dv
#define wow64_ext_glSecondaryColor3dvEXT umeshu_wow64_ext_glSecondaryColor3dvEXT
#define wow64_ext_glSecondaryColor3fv umeshu_wow64_ext_glSecondaryColor3fv
#define wow64_ext_glSecondaryColor3fvEXT umeshu_wow64_ext_glSecondaryColor3fvEXT
#define wow64_ext_glSecondaryColor3hvNV umeshu_wow64_ext_glSecondaryColor3hvNV
#define wow64_ext_glSecondaryColor3iv umeshu_wow64_ext_glSecondaryColor3iv
#define wow64_ext_glSecondaryColor3ivEXT umeshu_wow64_ext_glSecondaryColor3ivEXT
#define wow64_ext_glSecondaryColor3sv umeshu_wow64_ext_glSecondaryColor3sv
#define wow64_ext_glSecondaryColor3svEXT umeshu_wow64_ext_glSecondaryColor3svEXT
#define wow64_ext_glSecondaryColor3ubv umeshu_wow64_ext_glSecondaryColor3ubv
#define wow64_ext_glSecondaryColor3ubvEXT umeshu_wow64_ext_glSecondaryColor3ubvEXT
#define wow64_ext_glSecondaryColor3uiv umeshu_wow64_ext_glSecondaryColor3uiv
#define wow64_ext_glSecondaryColor3uivEXT umeshu_wow64_ext_glSecondaryColor3uivEXT
#define wow64_ext_glSecondaryColor3usv umeshu_wow64_ext_glSecondaryColor3usv
#define wow64_ext_glSecondaryColor3usvEXT umeshu_wow64_ext_glSecondaryColor3usvEXT
#define wow64_ext_glSecondaryColorP3uiv umeshu_wow64_ext_glSecondaryColorP3uiv
#define wow64_ext_glSecondaryColorPointer umeshu_wow64_ext_glSecondaryColorPointer
#define wow64_ext_glSecondaryColorPointerEXT umeshu_wow64_ext_glSecondaryColorPointerEXT
#define wow64_ext_glSecondaryColorPointerListIBM umeshu_wow64_ext_glSecondaryColorPointerListIBM
#define wow64_ext_glSelectPerfMonitorCountersAMD umeshu_wow64_ext_glSelectPerfMonitorCountersAMD
#define wow64_ext_glSemaphoreParameterivNV umeshu_wow64_ext_glSemaphoreParameterivNV
#define wow64_ext_glSemaphoreParameterui64vEXT umeshu_wow64_ext_glSemaphoreParameterui64vEXT
#define wow64_ext_glSeparableFilter2D umeshu_wow64_ext_glSeparableFilter2D
#define wow64_ext_glSeparableFilter2DEXT umeshu_wow64_ext_glSeparableFilter2DEXT
#define wow64_ext_glSetFragmentShaderConstantATI umeshu_wow64_ext_glSetFragmentShaderConstantATI
#define wow64_ext_glSetInvariantEXT umeshu_wow64_ext_glSetInvariantEXT
#define wow64_ext_glSetLocalConstantEXT umeshu_wow64_ext_glSetLocalConstantEXT
#define wow64_ext_glSetMultisamplefvAMD umeshu_wow64_ext_glSetMultisamplefvAMD
#define wow64_ext_glShaderBinary umeshu_wow64_ext_glShaderBinary
#define wow64_ext_glShaderSource umeshu_wow64_ext_glShaderSource
#define wow64_ext_glShaderSourceARB umeshu_wow64_ext_glShaderSourceARB
#define wow64_ext_glShadingRateImagePaletteNV umeshu_wow64_ext_glShadingRateImagePaletteNV
#define wow64_ext_glShadingRateSampleOrderCustomNV umeshu_wow64_ext_glShadingRateSampleOrderCustomNV
#define wow64_ext_glSharpenTexFuncSGIS umeshu_wow64_ext_glSharpenTexFuncSGIS
#define wow64_ext_glSignalSemaphoreEXT umeshu_wow64_ext_glSignalSemaphoreEXT
#define wow64_ext_glSignalSemaphoreui64NVX umeshu_wow64_ext_glSignalSemaphoreui64NVX
#define wow64_ext_glSpecializeShader umeshu_wow64_ext_glSpecializeShader
#define wow64_ext_glSpecializeShaderARB umeshu_wow64_ext_glSpecializeShaderARB
#define wow64_ext_glSpriteParameterfvSGIX umeshu_wow64_ext_glSpriteParameterfvSGIX
#define wow64_ext_glSpriteParameterivSGIX umeshu_wow64_ext_glSpriteParameterivSGIX
#define wow64_ext_glStencilFillPathInstancedNV umeshu_wow64_ext_glStencilFillPathInstancedNV
#define wow64_ext_glStencilStrokePathInstancedNV umeshu_wow64_ext_glStencilStrokePathInstancedNV
#define wow64_ext_glStencilThenCoverFillPathInstancedNV umeshu_wow64_ext_glStencilThenCoverFillPathInstancedNV
#define wow64_ext_glStencilThenCoverStrokePathInstancedNV umeshu_wow64_ext_glStencilThenCoverStrokePathInstancedNV
#define wow64_ext_glStringMarkerGREMEDY umeshu_wow64_ext_glStringMarkerGREMEDY
#define wow64_ext_glTangent3bvEXT umeshu_wow64_ext_glTangent3bvEXT
#define wow64_ext_glTangent3dvEXT umeshu_wow64_ext_glTangent3dvEXT
#define wow64_ext_glTangent3fvEXT umeshu_wow64_ext_glTangent3fvEXT
#define wow64_ext_glTangent3ivEXT umeshu_wow64_ext_glTangent3ivEXT
#define wow64_ext_glTangent3svEXT umeshu_wow64_ext_glTangent3svEXT
#define wow64_ext_glTangentPointerEXT umeshu_wow64_ext_glTangentPointerEXT
#define wow64_ext_glTexBumpParameterfvATI umeshu_wow64_ext_glTexBumpParameterfvATI
#define wow64_ext_glTexBumpParameterivATI umeshu_wow64_ext_glTexBumpParameterivATI
#define wow64_ext_glTexCoord1bvOES umeshu_wow64_ext_glTexCoord1bvOES
#define wow64_ext_glTexCoord1hvNV umeshu_wow64_ext_glTexCoord1hvNV
#define wow64_ext_glTexCoord1xvOES umeshu_wow64_ext_glTexCoord1xvOES
#define wow64_ext_glTexCoord2bvOES umeshu_wow64_ext_glTexCoord2bvOES
#define wow64_ext_glTexCoord2fColor3fVertex3fvSUN umeshu_wow64_ext_glTexCoord2fColor3fVertex3fvSUN
#define wow64_ext_glTexCoord2fColor4fNormal3fVertex3fvSUN umeshu_wow64_ext_glTexCoord2fColor4fNormal3fVertex3fvSUN
#define wow64_ext_glTexCoord2fColor4ubVertex3fvSUN umeshu_wow64_ext_glTexCoord2fColor4ubVertex3fvSUN
#define wow64_ext_glTexCoord2fNormal3fVertex3fvSUN umeshu_wow64_ext_glTexCoord2fNormal3fVertex3fvSUN
#define wow64_ext_glTexCoord2fVertex3fvSUN umeshu_wow64_ext_glTexCoord2fVertex3fvSUN
#define wow64_ext_glTexCoord2hvNV umeshu_wow64_ext_glTexCoord2hvNV
#define wow64_ext_glTexCoord2xvOES umeshu_wow64_ext_glTexCoord2xvOES
#define wow64_ext_glTexCoord3bvOES umeshu_wow64_ext_glTexCoord3bvOES
#define wow64_ext_glTexCoord3hvNV umeshu_wow64_ext_glTexCoord3hvNV
#define wow64_ext_glTexCoord3xvOES umeshu_wow64_ext_glTexCoord3xvOES
#define wow64_ext_glTexCoord4bvOES umeshu_wow64_ext_glTexCoord4bvOES
#define wow64_ext_glTexCoord4fColor4fNormal3fVertex4fvSUN umeshu_wow64_ext_glTexCoord4fColor4fNormal3fVertex4fvSUN
#define wow64_ext_glTexCoord4fVertex4fvSUN umeshu_wow64_ext_glTexCoord4fVertex4fvSUN
#define wow64_ext_glTexCoord4hvNV umeshu_wow64_ext_glTexCoord4hvNV
#define wow64_ext_glTexCoord4xvOES umeshu_wow64_ext_glTexCoord4xvOES
#define wow64_ext_glTexCoordP1uiv umeshu_wow64_ext_glTexCoordP1uiv
#define wow64_ext_glTexCoordP2uiv umeshu_wow64_ext_glTexCoordP2uiv
#define wow64_ext_glTexCoordP3uiv umeshu_wow64_ext_glTexCoordP3uiv
#define wow64_ext_glTexCoordP4uiv umeshu_wow64_ext_glTexCoordP4uiv
#define wow64_ext_glTexCoordPointerEXT umeshu_wow64_ext_glTexCoordPointerEXT
#define wow64_ext_glTexCoordPointerListIBM umeshu_wow64_ext_glTexCoordPointerListIBM
#define wow64_ext_glTexCoordPointervINTEL umeshu_wow64_ext_glTexCoordPointervINTEL
#define wow64_ext_glTexEnvxv umeshu_wow64_ext_glTexEnvxv
#define wow64_ext_glTexEnvxvOES umeshu_wow64_ext_glTexEnvxvOES
#define wow64_ext_glTexFilterFuncSGIS umeshu_wow64_ext_glTexFilterFuncSGIS
#define wow64_ext_glTexGenxvOES umeshu_wow64_ext_glTexGenxvOES
#define wow64_ext_glTexImage3D umeshu_wow64_ext_glTexImage3D
#define wow64_ext_glTexImage3DEXT umeshu_wow64_ext_glTexImage3DEXT
#define wow64_ext_glTexImage4DSGIS umeshu_wow64_ext_glTexImage4DSGIS
#define wow64_ext_glTexParameterIiv umeshu_wow64_ext_glTexParameterIiv
#define wow64_ext_glTexParameterIivEXT umeshu_wow64_ext_glTexParameterIivEXT
#define wow64_ext_glTexParameterIuiv umeshu_wow64_ext_glTexParameterIuiv
#define wow64_ext_glTexParameterIuivEXT umeshu_wow64_ext_glTexParameterIuivEXT
#define wow64_ext_glTexParameterxv umeshu_wow64_ext_glTexParameterxv
#define wow64_ext_glTexParameterxvOES umeshu_wow64_ext_glTexParameterxvOES
#define wow64_ext_glTexSubImage1DEXT umeshu_wow64_ext_glTexSubImage1DEXT
#define wow64_ext_glTexSubImage2DEXT umeshu_wow64_ext_glTexSubImage2DEXT
#define wow64_ext_glTexSubImage3D umeshu_wow64_ext_glTexSubImage3D
#define wow64_ext_glTexSubImage3DEXT umeshu_wow64_ext_glTexSubImage3DEXT
#define wow64_ext_glTexSubImage4DSGIS umeshu_wow64_ext_glTexSubImage4DSGIS
#define wow64_ext_glTextureImage1DEXT umeshu_wow64_ext_glTextureImage1DEXT
#define wow64_ext_glTextureImage2DEXT umeshu_wow64_ext_glTextureImage2DEXT
#define wow64_ext_glTextureImage3DEXT umeshu_wow64_ext_glTextureImage3DEXT
#define wow64_ext_glTextureParameterIiv umeshu_wow64_ext_glTextureParameterIiv
#define wow64_ext_glTextureParameterIivEXT umeshu_wow64_ext_glTextureParameterIivEXT
#define wow64_ext_glTextureParameterIuiv umeshu_wow64_ext_glTextureParameterIuiv
#define wow64_ext_glTextureParameterIuivEXT umeshu_wow64_ext_glTextureParameterIuivEXT
#define wow64_ext_glTextureParameterfv umeshu_wow64_ext_glTextureParameterfv
#define wow64_ext_glTextureParameterfvEXT umeshu_wow64_ext_glTextureParameterfvEXT
#define wow64_ext_glTextureParameteriv umeshu_wow64_ext_glTextureParameteriv
#define wow64_ext_glTextureParameterivEXT umeshu_wow64_ext_glTextureParameterivEXT
#define wow64_ext_glTextureRangeAPPLE umeshu_wow64_ext_glTextureRangeAPPLE
#define wow64_ext_glTextureSubImage1D umeshu_wow64_ext_glTextureSubImage1D
#define wow64_ext_glTextureSubImage1DEXT umeshu_wow64_ext_glTextureSubImage1DEXT
#define wow64_ext_glTextureSubImage2D umeshu_wow64_ext_glTextureSubImage2D
#define wow64_ext_glTextureSubImage2DEXT umeshu_wow64_ext_glTextureSubImage2DEXT
#define wow64_ext_glTextureSubImage3D umeshu_wow64_ext_glTextureSubImage3D
#define wow64_ext_glTextureSubImage3DEXT umeshu_wow64_ext_glTextureSubImage3DEXT
#define wow64_ext_glTransformFeedbackAttribsNV umeshu_wow64_ext_glTransformFeedbackAttribsNV
#define wow64_ext_glTransformFeedbackStreamAttribsNV umeshu_wow64_ext_glTransformFeedbackStreamAttribsNV
#define wow64_ext_glTransformFeedbackVaryings umeshu_wow64_ext_glTransformFeedbackVaryings
#define wow64_ext_glTransformFeedbackVaryingsEXT umeshu_wow64_ext_glTransformFeedbackVaryingsEXT
#define wow64_ext_glTransformFeedbackVaryingsNV umeshu_wow64_ext_glTransformFeedbackVaryingsNV
#define wow64_ext_glTransformPathNV umeshu_wow64_ext_glTransformPathNV
#define wow64_ext_glUniform1dv umeshu_wow64_ext_glUniform1dv
#define wow64_ext_glUniform1fv umeshu_wow64_ext_glUniform1fv
#define wow64_ext_glUniform1fvARB umeshu_wow64_ext_glUniform1fvARB
#define wow64_ext_glUniform1i64vARB umeshu_wow64_ext_glUniform1i64vARB
#define wow64_ext_glUniform1i64vNV umeshu_wow64_ext_glUniform1i64vNV
#define wow64_ext_glUniform1iv umeshu_wow64_ext_glUniform1iv
#define wow64_ext_glUniform1ivARB umeshu_wow64_ext_glUniform1ivARB
#define wow64_ext_glUniform1ui64vARB umeshu_wow64_ext_glUniform1ui64vARB
#define wow64_ext_glUniform1ui64vNV umeshu_wow64_ext_glUniform1ui64vNV
#define wow64_ext_glUniform1uiv umeshu_wow64_ext_glUniform1uiv
#define wow64_ext_glUniform1uivEXT umeshu_wow64_ext_glUniform1uivEXT
#define wow64_ext_glUniform2dv umeshu_wow64_ext_glUniform2dv
#define wow64_ext_glUniform2fv umeshu_wow64_ext_glUniform2fv
#define wow64_ext_glUniform2fvARB umeshu_wow64_ext_glUniform2fvARB
#define wow64_ext_glUniform2i64vARB umeshu_wow64_ext_glUniform2i64vARB
#define wow64_ext_glUniform2i64vNV umeshu_wow64_ext_glUniform2i64vNV
#define wow64_ext_glUniform2iv umeshu_wow64_ext_glUniform2iv
#define wow64_ext_glUniform2ivARB umeshu_wow64_ext_glUniform2ivARB
#define wow64_ext_glUniform2ui64vARB umeshu_wow64_ext_glUniform2ui64vARB
#define wow64_ext_glUniform2ui64vNV umeshu_wow64_ext_glUniform2ui64vNV
#define wow64_ext_glUniform2uiv umeshu_wow64_ext_glUniform2uiv
#define wow64_ext_glUniform2uivEXT umeshu_wow64_ext_glUniform2uivEXT
#define wow64_ext_glUniform3dv umeshu_wow64_ext_glUniform3dv
#define wow64_ext_glUniform3fv umeshu_wow64_ext_glUniform3fv
#define wow64_ext_glUniform3fvARB umeshu_wow64_ext_glUniform3fvARB
#define wow64_ext_glUniform3i64vARB umeshu_wow64_ext_glUniform3i64vARB
#define wow64_ext_glUniform3i64vNV umeshu_wow64_ext_glUniform3i64vNV
#define wow64_ext_glUniform3iv umeshu_wow64_ext_glUniform3iv
#define wow64_ext_glUniform3ivARB umeshu_wow64_ext_glUniform3ivARB
#define wow64_ext_glUniform3ui64vARB umeshu_wow64_ext_glUniform3ui64vARB
#define wow64_ext_glUniform3ui64vNV umeshu_wow64_ext_glUniform3ui64vNV
#define wow64_ext_glUniform3uiv umeshu_wow64_ext_glUniform3uiv
#define wow64_ext_glUniform3uivEXT umeshu_wow64_ext_glUniform3uivEXT
#define wow64_ext_glUniform4dv umeshu_wow64_ext_glUniform4dv
#define wow64_ext_glUniform4fv umeshu_wow64_ext_glUniform4fv
#define wow64_ext_glUniform4fvARB umeshu_wow64_ext_glUniform4fvARB
#define wow64_ext_glUniform4i64vARB umeshu_wow64_ext_glUniform4i64vARB
#define wow64_ext_glUniform4i64vNV umeshu_wow64_ext_glUniform4i64vNV
#define wow64_ext_glUniform4iv umeshu_wow64_ext_glUniform4iv
#define wow64_ext_glUniform4ivARB umeshu_wow64_ext_glUniform4ivARB
#define wow64_ext_glUniform4ui64vARB umeshu_wow64_ext_glUniform4ui64vARB
#define wow64_ext_glUniform4ui64vNV umeshu_wow64_ext_glUniform4ui64vNV
#define wow64_ext_glUniform4uiv umeshu_wow64_ext_glUniform4uiv
#define wow64_ext_glUniform4uivEXT umeshu_wow64_ext_glUniform4uivEXT
#define wow64_ext_glUniformHandleui64vARB umeshu_wow64_ext_glUniformHandleui64vARB
#define wow64_ext_glUniformHandleui64vNV umeshu_wow64_ext_glUniformHandleui64vNV
#define wow64_ext_glUniformMatrix2dv umeshu_wow64_ext_glUniformMatrix2dv
#define wow64_ext_glUniformMatrix2fv umeshu_wow64_ext_glUniformMatrix2fv
#define wow64_ext_glUniformMatrix2fvARB umeshu_wow64_ext_glUniformMatrix2fvARB
#define wow64_ext_glUniformMatrix2x3dv umeshu_wow64_ext_glUniformMatrix2x3dv
#define wow64_ext_glUniformMatrix2x3fv umeshu_wow64_ext_glUniformMatrix2x3fv
#define wow64_ext_glUniformMatrix2x4dv umeshu_wow64_ext_glUniformMatrix2x4dv
#define wow64_ext_glUniformMatrix2x4fv umeshu_wow64_ext_glUniformMatrix2x4fv
#define wow64_ext_glUniformMatrix3dv umeshu_wow64_ext_glUniformMatrix3dv
#define wow64_ext_glUniformMatrix3fv umeshu_wow64_ext_glUniformMatrix3fv
#define wow64_ext_glUniformMatrix3fvARB umeshu_wow64_ext_glUniformMatrix3fvARB
#define wow64_ext_glUniformMatrix3x2dv umeshu_wow64_ext_glUniformMatrix3x2dv
#define wow64_ext_glUniformMatrix3x2fv umeshu_wow64_ext_glUniformMatrix3x2fv
#define wow64_ext_glUniformMatrix3x4dv umeshu_wow64_ext_glUniformMatrix3x4dv
#define wow64_ext_glUniformMatrix3x4fv umeshu_wow64_ext_glUniformMatrix3x4fv
#define wow64_ext_glUniformMatrix4dv umeshu_wow64_ext_glUniformMatrix4dv
#define wow64_ext_glUniformMatrix4fv umeshu_wow64_ext_glUniformMatrix4fv
#define wow64_ext_glUniformMatrix4fvARB umeshu_wow64_ext_glUniformMatrix4fvARB
#define wow64_ext_glUniformMatrix4x2dv umeshu_wow64_ext_glUniformMatrix4x2dv
#define wow64_ext_glUniformMatrix4x2fv umeshu_wow64_ext_glUniformMatrix4x2fv
#define wow64_ext_glUniformMatrix4x3dv umeshu_wow64_ext_glUniformMatrix4x3dv
#define wow64_ext_glUniformMatrix4x3fv umeshu_wow64_ext_glUniformMatrix4x3fv
#define wow64_ext_glUniformSubroutinesuiv umeshu_wow64_ext_glUniformSubroutinesuiv
#define wow64_ext_glUniformui64vNV umeshu_wow64_ext_glUniformui64vNV
#define wow64_ext_glUpdateObjectBufferATI umeshu_wow64_ext_glUpdateObjectBufferATI
#define wow64_ext_glVDPAUGetSurfaceivNV umeshu_wow64_ext_glVDPAUGetSurfaceivNV
#define wow64_ext_glVDPAUInitNV umeshu_wow64_ext_glVDPAUInitNV
#define wow64_ext_glVDPAUMapSurfacesNV umeshu_wow64_ext_glVDPAUMapSurfacesNV
#define wow64_ext_glVDPAURegisterOutputSurfaceNV umeshu_wow64_ext_glVDPAURegisterOutputSurfaceNV
#define wow64_ext_glVDPAURegisterVideoSurfaceNV umeshu_wow64_ext_glVDPAURegisterVideoSurfaceNV
#define wow64_ext_glVDPAURegisterVideoSurfaceWithPictureStructureNV umeshu_wow64_ext_glVDPAURegisterVideoSurfaceWithPictureStructureNV
#define wow64_ext_glVDPAUUnmapSurfacesNV umeshu_wow64_ext_glVDPAUUnmapSurfacesNV
#define wow64_ext_glVariantPointerEXT umeshu_wow64_ext_glVariantPointerEXT
#define wow64_ext_glVariantbvEXT umeshu_wow64_ext_glVariantbvEXT
#define wow64_ext_glVariantdvEXT umeshu_wow64_ext_glVariantdvEXT
#define wow64_ext_glVariantfvEXT umeshu_wow64_ext_glVariantfvEXT
#define wow64_ext_glVariantivEXT umeshu_wow64_ext_glVariantivEXT
#define wow64_ext_glVariantsvEXT umeshu_wow64_ext_glVariantsvEXT
#define wow64_ext_glVariantubvEXT umeshu_wow64_ext_glVariantubvEXT
#define wow64_ext_glVariantuivEXT umeshu_wow64_ext_glVariantuivEXT
#define wow64_ext_glVariantusvEXT umeshu_wow64_ext_glVariantusvEXT
#define wow64_ext_glVertex2bvOES umeshu_wow64_ext_glVertex2bvOES
#define wow64_ext_glVertex2hvNV umeshu_wow64_ext_glVertex2hvNV
#define wow64_ext_glVertex2xvOES umeshu_wow64_ext_glVertex2xvOES
#define wow64_ext_glVertex3bvOES umeshu_wow64_ext_glVertex3bvOES
#define wow64_ext_glVertex3hvNV umeshu_wow64_ext_glVertex3hvNV
#define wow64_ext_glVertex3xvOES umeshu_wow64_ext_glVertex3xvOES
#define wow64_ext_glVertex4bvOES umeshu_wow64_ext_glVertex4bvOES
#define wow64_ext_glVertex4hvNV umeshu_wow64_ext_glVertex4hvNV
#define wow64_ext_glVertex4xvOES umeshu_wow64_ext_glVertex4xvOES
#define wow64_ext_glVertexArrayRangeAPPLE umeshu_wow64_ext_glVertexArrayRangeAPPLE
#define wow64_ext_glVertexArrayRangeNV umeshu_wow64_ext_glVertexArrayRangeNV
#define wow64_ext_glVertexArrayVertexBuffers umeshu_wow64_ext_glVertexArrayVertexBuffers
#define wow64_ext_glVertexAttrib1dv umeshu_wow64_ext_glVertexAttrib1dv
#define wow64_ext_glVertexAttrib1dvARB umeshu_wow64_ext_glVertexAttrib1dvARB
#define wow64_ext_glVertexAttrib1dvNV umeshu_wow64_ext_glVertexAttrib1dvNV
#define wow64_ext_glVertexAttrib1fv umeshu_wow64_ext_glVertexAttrib1fv
#define wow64_ext_glVertexAttrib1fvARB umeshu_wow64_ext_glVertexAttrib1fvARB
#define wow64_ext_glVertexAttrib1fvNV umeshu_wow64_ext_glVertexAttrib1fvNV
#define wow64_ext_glVertexAttrib1hvNV umeshu_wow64_ext_glVertexAttrib1hvNV
#define wow64_ext_glVertexAttrib1sv umeshu_wow64_ext_glVertexAttrib1sv
#define wow64_ext_glVertexAttrib1svARB umeshu_wow64_ext_glVertexAttrib1svARB
#define wow64_ext_glVertexAttrib1svNV umeshu_wow64_ext_glVertexAttrib1svNV
#define wow64_ext_glVertexAttrib2dv umeshu_wow64_ext_glVertexAttrib2dv
#define wow64_ext_glVertexAttrib2dvARB umeshu_wow64_ext_glVertexAttrib2dvARB
#define wow64_ext_glVertexAttrib2dvNV umeshu_wow64_ext_glVertexAttrib2dvNV
#define wow64_ext_glVertexAttrib2fv umeshu_wow64_ext_glVertexAttrib2fv
#define wow64_ext_glVertexAttrib2fvARB umeshu_wow64_ext_glVertexAttrib2fvARB
#define wow64_ext_glVertexAttrib2fvNV umeshu_wow64_ext_glVertexAttrib2fvNV
#define wow64_ext_glVertexAttrib2hvNV umeshu_wow64_ext_glVertexAttrib2hvNV
#define wow64_ext_glVertexAttrib2sv umeshu_wow64_ext_glVertexAttrib2sv
#define wow64_ext_glVertexAttrib2svARB umeshu_wow64_ext_glVertexAttrib2svARB
#define wow64_ext_glVertexAttrib2svNV umeshu_wow64_ext_glVertexAttrib2svNV
#define wow64_ext_glVertexAttrib3dv umeshu_wow64_ext_glVertexAttrib3dv
#define wow64_ext_glVertexAttrib3dvARB umeshu_wow64_ext_glVertexAttrib3dvARB
#define wow64_ext_glVertexAttrib3dvNV umeshu_wow64_ext_glVertexAttrib3dvNV
#define wow64_ext_glVertexAttrib3fv umeshu_wow64_ext_glVertexAttrib3fv
#define wow64_ext_glVertexAttrib3fvARB umeshu_wow64_ext_glVertexAttrib3fvARB
#define wow64_ext_glVertexAttrib3fvNV umeshu_wow64_ext_glVertexAttrib3fvNV
#define wow64_ext_glVertexAttrib3hvNV umeshu_wow64_ext_glVertexAttrib3hvNV
#define wow64_ext_glVertexAttrib3sv umeshu_wow64_ext_glVertexAttrib3sv
#define wow64_ext_glVertexAttrib3svARB umeshu_wow64_ext_glVertexAttrib3svARB
#define wow64_ext_glVertexAttrib3svNV umeshu_wow64_ext_glVertexAttrib3svNV
#define wow64_ext_glVertexAttrib4Nbv umeshu_wow64_ext_glVertexAttrib4Nbv
#define wow64_ext_glVertexAttrib4NbvARB umeshu_wow64_ext_glVertexAttrib4NbvARB
#define wow64_ext_glVertexAttrib4Niv umeshu_wow64_ext_glVertexAttrib4Niv
#define wow64_ext_glVertexAttrib4NivARB umeshu_wow64_ext_glVertexAttrib4NivARB
#define wow64_ext_glVertexAttrib4Nsv umeshu_wow64_ext_glVertexAttrib4Nsv
#define wow64_ext_glVertexAttrib4NsvARB umeshu_wow64_ext_glVertexAttrib4NsvARB
#define wow64_ext_glVertexAttrib4Nubv umeshu_wow64_ext_glVertexAttrib4Nubv
#define wow64_ext_glVertexAttrib4NubvARB umeshu_wow64_ext_glVertexAttrib4NubvARB
#define wow64_ext_glVertexAttrib4Nuiv umeshu_wow64_ext_glVertexAttrib4Nuiv
#define wow64_ext_glVertexAttrib4NuivARB umeshu_wow64_ext_glVertexAttrib4NuivARB
#define wow64_ext_glVertexAttrib4Nusv umeshu_wow64_ext_glVertexAttrib4Nusv
#define wow64_ext_glVertexAttrib4NusvARB umeshu_wow64_ext_glVertexAttrib4NusvARB
#define wow64_ext_glVertexAttrib4bv umeshu_wow64_ext_glVertexAttrib4bv
#define wow64_ext_glVertexAttrib4bvARB umeshu_wow64_ext_glVertexAttrib4bvARB
#define wow64_ext_glVertexAttrib4dv umeshu_wow64_ext_glVertexAttrib4dv
#define wow64_ext_glVertexAttrib4dvARB umeshu_wow64_ext_glVertexAttrib4dvARB
#define wow64_ext_glVertexAttrib4dvNV umeshu_wow64_ext_glVertexAttrib4dvNV
#define wow64_ext_glVertexAttrib4fv umeshu_wow64_ext_glVertexAttrib4fv
#define wow64_ext_glVertexAttrib4fvARB umeshu_wow64_ext_glVertexAttrib4fvARB
#define wow64_ext_glVertexAttrib4fvNV umeshu_wow64_ext_glVertexAttrib4fvNV
#define wow64_ext_glVertexAttrib4hvNV umeshu_wow64_ext_glVertexAttrib4hvNV
#define wow64_ext_glVertexAttrib4iv umeshu_wow64_ext_glVertexAttrib4iv
#define wow64_ext_glVertexAttrib4ivARB umeshu_wow64_ext_glVertexAttrib4ivARB
#define wow64_ext_glVertexAttrib4sv umeshu_wow64_ext_glVertexAttrib4sv
#define wow64_ext_glVertexAttrib4svARB umeshu_wow64_ext_glVertexAttrib4svARB
#define wow64_ext_glVertexAttrib4svNV umeshu_wow64_ext_glVertexAttrib4svNV
#define wow64_ext_glVertexAttrib4ubv umeshu_wow64_ext_glVertexAttrib4ubv
#define wow64_ext_glVertexAttrib4ubvARB umeshu_wow64_ext_glVertexAttrib4ubvARB
#define wow64_ext_glVertexAttrib4ubvNV umeshu_wow64_ext_glVertexAttrib4ubvNV
#define wow64_ext_glVertexAttrib4uiv umeshu_wow64_ext_glVertexAttrib4uiv
#define wow64_ext_glVertexAttrib4uivARB umeshu_wow64_ext_glVertexAttrib4uivARB
#define wow64_ext_glVertexAttrib4usv umeshu_wow64_ext_glVertexAttrib4usv
#define wow64_ext_glVertexAttrib4usvARB umeshu_wow64_ext_glVertexAttrib4usvARB
#define wow64_ext_glVertexAttribI1iv umeshu_wow64_ext_glVertexAttribI1iv
#define wow64_ext_glVertexAttribI1ivEXT umeshu_wow64_ext_glVertexAttribI1ivEXT
#define wow64_ext_glVertexAttribI1uiv umeshu_wow64_ext_glVertexAttribI1uiv
#define wow64_ext_glVertexAttribI1uivEXT umeshu_wow64_ext_glVertexAttribI1uivEXT
#define wow64_ext_glVertexAttribI2iv umeshu_wow64_ext_glVertexAttribI2iv
#define wow64_ext_glVertexAttribI2ivEXT umeshu_wow64_ext_glVertexAttribI2ivEXT
#define wow64_ext_glVertexAttribI2uiv umeshu_wow64_ext_glVertexAttribI2uiv
#define wow64_ext_glVertexAttribI2uivEXT umeshu_wow64_ext_glVertexAttribI2uivEXT
#define wow64_ext_glVertexAttribI3iv umeshu_wow64_ext_glVertexAttribI3iv
#define wow64_ext_glVertexAttribI3ivEXT umeshu_wow64_ext_glVertexAttribI3ivEXT
#define wow64_ext_glVertexAttribI3uiv umeshu_wow64_ext_glVertexAttribI3uiv
#define wow64_ext_glVertexAttribI3uivEXT umeshu_wow64_ext_glVertexAttribI3uivEXT
#define wow64_ext_glVertexAttribI4bv umeshu_wow64_ext_glVertexAttribI4bv
#define wow64_ext_glVertexAttribI4bvEXT umeshu_wow64_ext_glVertexAttribI4bvEXT
#define wow64_ext_glVertexAttribI4iv umeshu_wow64_ext_glVertexAttribI4iv
#define wow64_ext_glVertexAttribI4ivEXT umeshu_wow64_ext_glVertexAttribI4ivEXT
#define wow64_ext_glVertexAttribI4sv umeshu_wow64_ext_glVertexAttribI4sv
#define wow64_ext_glVertexAttribI4svEXT umeshu_wow64_ext_glVertexAttribI4svEXT
#define wow64_ext_glVertexAttribI4ubv umeshu_wow64_ext_glVertexAttribI4ubv
#define wow64_ext_glVertexAttribI4ubvEXT umeshu_wow64_ext_glVertexAttribI4ubvEXT
#define wow64_ext_glVertexAttribI4uiv umeshu_wow64_ext_glVertexAttribI4uiv
#define wow64_ext_glVertexAttribI4uivEXT umeshu_wow64_ext_glVertexAttribI4uivEXT
#define wow64_ext_glVertexAttribI4usv umeshu_wow64_ext_glVertexAttribI4usv
#define wow64_ext_glVertexAttribI4usvEXT umeshu_wow64_ext_glVertexAttribI4usvEXT
#define wow64_ext_glVertexAttribIPointer umeshu_wow64_ext_glVertexAttribIPointer
#define wow64_ext_glVertexAttribIPointerEXT umeshu_wow64_ext_glVertexAttribIPointerEXT
#define wow64_ext_glVertexAttribL1dv umeshu_wow64_ext_glVertexAttribL1dv
#define wow64_ext_glVertexAttribL1dvEXT umeshu_wow64_ext_glVertexAttribL1dvEXT
#define wow64_ext_glVertexAttribL1i64vNV umeshu_wow64_ext_glVertexAttribL1i64vNV
#define wow64_ext_glVertexAttribL1ui64vARB umeshu_wow64_ext_glVertexAttribL1ui64vARB
#define wow64_ext_glVertexAttribL1ui64vNV umeshu_wow64_ext_glVertexAttribL1ui64vNV
#define wow64_ext_glVertexAttribL2dv umeshu_wow64_ext_glVertexAttribL2dv
#define wow64_ext_glVertexAttribL2dvEXT umeshu_wow64_ext_glVertexAttribL2dvEXT
#define wow64_ext_glVertexAttribL2i64vNV umeshu_wow64_ext_glVertexAttribL2i64vNV
#define wow64_ext_glVertexAttribL2ui64vNV umeshu_wow64_ext_glVertexAttribL2ui64vNV
#define wow64_ext_glVertexAttribL3dv umeshu_wow64_ext_glVertexAttribL3dv
#define wow64_ext_glVertexAttribL3dvEXT umeshu_wow64_ext_glVertexAttribL3dvEXT
#define wow64_ext_glVertexAttribL3i64vNV umeshu_wow64_ext_glVertexAttribL3i64vNV
#define wow64_ext_glVertexAttribL3ui64vNV umeshu_wow64_ext_glVertexAttribL3ui64vNV
#define wow64_ext_glVertexAttribL4dv umeshu_wow64_ext_glVertexAttribL4dv
#define wow64_ext_glVertexAttribL4dvEXT umeshu_wow64_ext_glVertexAttribL4dvEXT
#define wow64_ext_glVertexAttribL4i64vNV umeshu_wow64_ext_glVertexAttribL4i64vNV
#define wow64_ext_glVertexAttribL4ui64vNV umeshu_wow64_ext_glVertexAttribL4ui64vNV
#define wow64_ext_glVertexAttribLPointer umeshu_wow64_ext_glVertexAttribLPointer
#define wow64_ext_glVertexAttribLPointerEXT umeshu_wow64_ext_glVertexAttribLPointerEXT
#define wow64_ext_glVertexAttribP1uiv umeshu_wow64_ext_glVertexAttribP1uiv
#define wow64_ext_glVertexAttribP2uiv umeshu_wow64_ext_glVertexAttribP2uiv
#define wow64_ext_glVertexAttribP3uiv umeshu_wow64_ext_glVertexAttribP3uiv
#define wow64_ext_glVertexAttribP4uiv umeshu_wow64_ext_glVertexAttribP4uiv
#define wow64_ext_glVertexAttribPointer umeshu_wow64_ext_glVertexAttribPointer
#define wow64_ext_glVertexAttribPointerARB umeshu_wow64_ext_glVertexAttribPointerARB
#define wow64_ext_glVertexAttribPointerNV umeshu_wow64_ext_glVertexAttribPointerNV
#define wow64_ext_glVertexAttribs1dvNV umeshu_wow64_ext_glVertexAttribs1dvNV
#define wow64_ext_glVertexAttribs1fvNV umeshu_wow64_ext_glVertexAttribs1fvNV
#define wow64_ext_glVertexAttribs1hvNV umeshu_wow64_ext_glVertexAttribs1hvNV
#define wow64_ext_glVertexAttribs1svNV umeshu_wow64_ext_glVertexAttribs1svNV
#define wow64_ext_glVertexAttribs2dvNV umeshu_wow64_ext_glVertexAttribs2dvNV
#define wow64_ext_glVertexAttribs2fvNV umeshu_wow64_ext_glVertexAttribs2fvNV
#define wow64_ext_glVertexAttribs2hvNV umeshu_wow64_ext_glVertexAttribs2hvNV
#define wow64_ext_glVertexAttribs2svNV umeshu_wow64_ext_glVertexAttribs2svNV
#define wow64_ext_glVertexAttribs3dvNV umeshu_wow64_ext_glVertexAttribs3dvNV
#define wow64_ext_glVertexAttribs3fvNV umeshu_wow64_ext_glVertexAttribs3fvNV
#define wow64_ext_glVertexAttribs3hvNV umeshu_wow64_ext_glVertexAttribs3hvNV
#define wow64_ext_glVertexAttribs3svNV umeshu_wow64_ext_glVertexAttribs3svNV
#define wow64_ext_glVertexAttribs4dvNV umeshu_wow64_ext_glVertexAttribs4dvNV
#define wow64_ext_glVertexAttribs4fvNV umeshu_wow64_ext_glVertexAttribs4fvNV
#define wow64_ext_glVertexAttribs4hvNV umeshu_wow64_ext_glVertexAttribs4hvNV
#define wow64_ext_glVertexAttribs4svNV umeshu_wow64_ext_glVertexAttribs4svNV
#define wow64_ext_glVertexAttribs4ubvNV umeshu_wow64_ext_glVertexAttribs4ubvNV
#define wow64_ext_glVertexP2uiv umeshu_wow64_ext_glVertexP2uiv
#define wow64_ext_glVertexP3uiv umeshu_wow64_ext_glVertexP3uiv
#define wow64_ext_glVertexP4uiv umeshu_wow64_ext_glVertexP4uiv
#define wow64_ext_glVertexPointerEXT umeshu_wow64_ext_glVertexPointerEXT
#define wow64_ext_glVertexPointerListIBM umeshu_wow64_ext_glVertexPointerListIBM
#define wow64_ext_glVertexPointervINTEL umeshu_wow64_ext_glVertexPointervINTEL
#define wow64_ext_glVertexStream1dvATI umeshu_wow64_ext_glVertexStream1dvATI
#define wow64_ext_glVertexStream1fvATI umeshu_wow64_ext_glVertexStream1fvATI
#define wow64_ext_glVertexStream1ivATI umeshu_wow64_ext_glVertexStream1ivATI
#define wow64_ext_glVertexStream1svATI umeshu_wow64_ext_glVertexStream1svATI
#define wow64_ext_glVertexStream2dvATI umeshu_wow64_ext_glVertexStream2dvATI
#define wow64_ext_glVertexStream2fvATI umeshu_wow64_ext_glVertexStream2fvATI
#define wow64_ext_glVertexStream2ivATI umeshu_wow64_ext_glVertexStream2ivATI
#define wow64_ext_glVertexStream2svATI umeshu_wow64_ext_glVertexStream2svATI
#define wow64_ext_glVertexStream3dvATI umeshu_wow64_ext_glVertexStream3dvATI
#define wow64_ext_glVertexStream3fvATI umeshu_wow64_ext_glVertexStream3fvATI
#define wow64_ext_glVertexStream3ivATI umeshu_wow64_ext_glVertexStream3ivATI
#define wow64_ext_glVertexStream3svATI umeshu_wow64_ext_glVertexStream3svATI
#define wow64_ext_glVertexStream4dvATI umeshu_wow64_ext_glVertexStream4dvATI
#define wow64_ext_glVertexStream4fvATI umeshu_wow64_ext_glVertexStream4fvATI
#define wow64_ext_glVertexStream4ivATI umeshu_wow64_ext_glVertexStream4ivATI
#define wow64_ext_glVertexStream4svATI umeshu_wow64_ext_glVertexStream4svATI
#define wow64_ext_glVertexWeightPointerEXT umeshu_wow64_ext_glVertexWeightPointerEXT
#define wow64_ext_glVertexWeightfvEXT umeshu_wow64_ext_glVertexWeightfvEXT
#define wow64_ext_glVertexWeighthvNV umeshu_wow64_ext_glVertexWeighthvNV
#define wow64_ext_glVideoCaptureNV umeshu_wow64_ext_glVideoCaptureNV
#define wow64_ext_glVideoCaptureStreamParameterdvNV umeshu_wow64_ext_glVideoCaptureStreamParameterdvNV
#define wow64_ext_glVideoCaptureStreamParameterfvNV umeshu_wow64_ext_glVideoCaptureStreamParameterfvNV
#define wow64_ext_glVideoCaptureStreamParameterivNV umeshu_wow64_ext_glVideoCaptureStreamParameterivNV
#define wow64_ext_glViewportArrayv umeshu_wow64_ext_glViewportArrayv
#define wow64_ext_glViewportIndexedfv umeshu_wow64_ext_glViewportIndexedfv
#define wow64_ext_glWaitSemaphoreEXT umeshu_wow64_ext_glWaitSemaphoreEXT
#define wow64_ext_glWaitSemaphoreui64NVX umeshu_wow64_ext_glWaitSemaphoreui64NVX
#define wow64_ext_glWaitSync umeshu_wow64_ext_glWaitSync
#define wow64_ext_glWeightPathsNV umeshu_wow64_ext_glWeightPathsNV
#define wow64_ext_glWeightPointerARB umeshu_wow64_ext_glWeightPointerARB
#define wow64_ext_glWeightbvARB umeshu_wow64_ext_glWeightbvARB
#define wow64_ext_glWeightdvARB umeshu_wow64_ext_glWeightdvARB
#define wow64_ext_glWeightfvARB umeshu_wow64_ext_glWeightfvARB
#define wow64_ext_glWeightivARB umeshu_wow64_ext_glWeightivARB
#define wow64_ext_glWeightsvARB umeshu_wow64_ext_glWeightsvARB
#define wow64_ext_glWeightubvARB umeshu_wow64_ext_glWeightubvARB
#define wow64_ext_glWeightuivARB umeshu_wow64_ext_glWeightuivARB
#define wow64_ext_glWeightusvARB umeshu_wow64_ext_glWeightusvARB
#define wow64_ext_glWindowPos2dv umeshu_wow64_ext_glWindowPos2dv
#define wow64_ext_glWindowPos2dvARB umeshu_wow64_ext_glWindowPos2dvARB
#define wow64_ext_glWindowPos2dvMESA umeshu_wow64_ext_glWindowPos2dvMESA
#define wow64_ext_glWindowPos2fv umeshu_wow64_ext_glWindowPos2fv
#define wow64_ext_glWindowPos2fvARB umeshu_wow64_ext_glWindowPos2fvARB
#define wow64_ext_glWindowPos2fvMESA umeshu_wow64_ext_glWindowPos2fvMESA
#define wow64_ext_glWindowPos2iv umeshu_wow64_ext_glWindowPos2iv
#define wow64_ext_glWindowPos2ivARB umeshu_wow64_ext_glWindowPos2ivARB
#define wow64_ext_glWindowPos2ivMESA umeshu_wow64_ext_glWindowPos2ivMESA
#define wow64_ext_glWindowPos2sv umeshu_wow64_ext_glWindowPos2sv
#define wow64_ext_glWindowPos2svARB umeshu_wow64_ext_glWindowPos2svARB
#define wow64_ext_glWindowPos2svMESA umeshu_wow64_ext_glWindowPos2svMESA
#define wow64_ext_glWindowPos3dv umeshu_wow64_ext_glWindowPos3dv
#define wow64_ext_glWindowPos3dvARB umeshu_wow64_ext_glWindowPos3dvARB
#define wow64_ext_glWindowPos3dvMESA umeshu_wow64_ext_glWindowPos3dvMESA
#define wow64_ext_glWindowPos3fv umeshu_wow64_ext_glWindowPos3fv
#define wow64_ext_glWindowPos3fvARB umeshu_wow64_ext_glWindowPos3fvARB
#define wow64_ext_glWindowPos3fvMESA umeshu_wow64_ext_glWindowPos3fvMESA
#define wow64_ext_glWindowPos3iv umeshu_wow64_ext_glWindowPos3iv
#define wow64_ext_glWindowPos3ivARB umeshu_wow64_ext_glWindowPos3ivARB
#define wow64_ext_glWindowPos3ivMESA umeshu_wow64_ext_glWindowPos3ivMESA
#define wow64_ext_glWindowPos3sv umeshu_wow64_ext_glWindowPos3sv
#define wow64_ext_glWindowPos3svARB umeshu_wow64_ext_glWindowPos3svARB
#define wow64_ext_glWindowPos3svMESA umeshu_wow64_ext_glWindowPos3svMESA
#define wow64_ext_glWindowPos4dvMESA umeshu_wow64_ext_glWindowPos4dvMESA
#define wow64_ext_glWindowPos4fvMESA umeshu_wow64_ext_glWindowPos4fvMESA
#define wow64_ext_glWindowPos4ivMESA umeshu_wow64_ext_glWindowPos4ivMESA
#define wow64_ext_glWindowPos4svMESA umeshu_wow64_ext_glWindowPos4svMESA
#define wow64_ext_glWindowRectanglesEXT umeshu_wow64_ext_glWindowRectanglesEXT
#define wow64_ext_wglAllocateMemoryNV umeshu_wow64_ext_wglAllocateMemoryNV
#define wow64_ext_wglBindTexImageARB umeshu_wow64_ext_wglBindTexImageARB
#define wow64_ext_wglCreateContextAttribsARB umeshu_wow64_ext_wglCreateContextAttribsARB
#define wow64_ext_wglCreatePbufferARB umeshu_wow64_ext_wglCreatePbufferARB
#define wow64_ext_wglDestroyPbufferARB umeshu_wow64_ext_wglDestroyPbufferARB
#define wow64_ext_wglFreeMemoryNV umeshu_wow64_ext_wglFreeMemoryNV
#define wow64_ext_wglGetPbufferDCARB umeshu_wow64_ext_wglGetPbufferDCARB
#define wow64_ext_wglMakeContextCurrentARB umeshu_wow64_ext_wglMakeContextCurrentARB
#define wow64_ext_wglQueryCurrentRendererIntegerWINE umeshu_wow64_ext_wglQueryCurrentRendererIntegerWINE
#define wow64_ext_wglQueryCurrentRendererStringWINE umeshu_wow64_ext_wglQueryCurrentRendererStringWINE
#define wow64_ext_wglQueryPbufferARB umeshu_wow64_ext_wglQueryPbufferARB
#define wow64_ext_wglQueryRendererIntegerWINE umeshu_wow64_ext_wglQueryRendererIntegerWINE
#define wow64_ext_wglQueryRendererStringWINE umeshu_wow64_ext_wglQueryRendererStringWINE
#define wow64_ext_wglReleasePbufferDCARB umeshu_wow64_ext_wglReleasePbufferDCARB
#define wow64_ext_wglReleaseTexImageARB umeshu_wow64_ext_wglReleaseTexImageARB
#define wow64_ext_wglSetPbufferAttribARB umeshu_wow64_ext_wglSetPbufferAttribARB
#define wow64_ext_wglSetPixelFormatWINE umeshu_wow64_ext_wglSetPixelFormatWINE

#endif /* UMESHU_OPENGL_WOW64_END_H */
