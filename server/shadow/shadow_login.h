#ifndef FREERDP_SHADOW_LOGIN_H
#define FREERDP_SHADOW_LOGIN_H
#include <freerdp/server/shadow.h>
BOOL shadow_login_enabled(const rdpShadowClient* client);
BOOL shadow_login_begin(rdpShadowClient* client);
void shadow_login_free(rdpShadowClient* client);
BOOL shadow_login_pending(const rdpShadowClient* client);
BOOL shadow_login_dirty(const rdpShadowClient* client);
void shadow_login_clean(rdpShadowClient* client);
BOOL shadow_login_render(rdpShadowClient* client);
rdpShadowSurface* shadow_login_surface(rdpShadowClient* client);
BOOL shadow_login_owns_key(const rdpShadowClient* client, UINT16 flags, UINT8 code);
BOOL shadow_login_key(rdpShadowClient* client, UINT16 flags, UINT8 code);
BOOL shadow_login_owns_unicode(const rdpShadowClient* client, UINT16 flags, UINT16 code);
BOOL shadow_login_owns_mouse(const rdpShadowClient* client, UINT16 flags);
BOOL shadow_login_unicode(rdpShadowClient* client, UINT16 flags, UINT16 code);
BOOL shadow_login_mouse(rdpShadowClient* client, UINT16 flags, UINT16 x, UINT16 y);
BOOL shadow_login_sync(rdpShadowClient* client, UINT32 flags);
#endif
