/* Local Shadow login form. Credentials and pixels belong to one connection only. */
#include <freerdp/config.h>
#include <winpr/crt.h>
#include <winpr/sysinfo.h>
#include <freerdp/log.h>
#include <cairo/cairo.h>
#include <xkbcommon/xkbcommon.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include "shadow.h"
#include "shadow_login.h"
#define TAG SERVER_TAG("shadow.login")
#define LOGIN_TEXT_MAX 512

typedef struct {
 BOOL pending, dirty, selectAll, alt, shift;
 UINT32 focus, failures;
 UINT64 nextTry;
 UINT16 surrogate, unicodeHeld;
 BOOL mouseHeld;
 BYTE held[128];
 char user[LOGIN_TEXT_MAX], password[LOGIN_TEXT_MAX];
 struct xkb_context* xkb;
 struct xkb_keymap* keymap;
 struct xkb_state* state;
 BOOL russian;
 rdpShadowSurface* surface;
} ShadowLogin;
static ShadowLogin* login_of(const rdpShadowClient* client) { return client->login; }
BOOL shadow_login_pending(const rdpShadowClient* client) {
 const ShadowLogin* login=login_of(client); return login && login->pending;
}
BOOL shadow_login_dirty(const rdpShadowClient* client) {
 const ShadowLogin* login=login_of(client);return login && login->dirty;
}
void shadow_login_clean(rdpShadowClient* client) { ShadowLogin* login=login_of(client);if(login)login->dirty=FALSE; }
BOOL shadow_login_enabled(const rdpShadowClient* client) {
 const char* value=getenv("FREERDP_SHADOW_LOGIN_SCREEN");
 return client->server->authentication && value && strcmp(value,"1")==0 &&
 !freerdp_settings_get_bool(client->context.settings,FreeRDP_NlaSecurity) &&
 !freerdp_settings_get_bool(client->context.settings,FreeRDP_ExtSecurity);
}
static BOOL set_layout(ShadowLogin* login, BOOL russian) {
 const struct xkb_rule_names names={.rules="evdev",.model="pc105",.layout=russian?"ru":"us"};
 struct xkb_keymap* map=xkb_keymap_new_from_names(login->xkb,&names,XKB_KEYMAP_COMPILE_NO_FLAGS);
 if(!map)return FALSE;
 struct xkb_state* state=xkb_state_new(map);
 if(!state){xkb_keymap_unref(map);return FALSE;}
 if(login->state) {
  xkb_mod_mask_t locked=0;
  const char* mods[]={XKB_MOD_NAME_CAPS,XKB_MOD_NAME_NUM};
  for(size_t i=0;i<2;i++) {
   xkb_mod_index_t index=xkb_keymap_mod_get_index(map,mods[i]);
   if(index<32 && xkb_state_mod_name_is_active(login->state,mods[i],XKB_STATE_MODS_LOCKED)>0)locked|=1u<<index;
  }
  xkb_state_update_mask(state,0,0,locked,0,0,0);
 }
 xkb_state_unref(login->state);xkb_keymap_unref(login->keymap);
 login->keymap=map;login->state=state;login->russian=russian;
 login->alt=FALSE;login->shift=FALSE;login->dirty=TRUE;return TRUE;
}
BOOL shadow_login_begin(rdpShadowClient* client) {
 ShadowLogin* login=calloc(1,sizeof(*login));if(!login)return FALSE;
 client->login=login;login->pending=TRUE;login->dirty=TRUE;login->focus=0;
 login->xkb=xkb_context_new(XKB_CONTEXT_NO_FLAGS);
 if(!login->xkb || !set_layout(login,FALSE))return FALSE;
 client->mayView=FALSE;client->mayInteract=FALSE;client->inLobby=TRUE;
 WLog_INFO(TAG,"Private PAM login screen enabled");
 return TRUE;
}
void shadow_login_free(rdpShadowClient* client) {
 ShadowLogin* login=login_of(client);if(!login)return;
 xkb_state_unref(login->state);xkb_keymap_unref(login->keymap);xkb_context_unref(login->xkb);
 shadow_surface_free(login->surface);SecureZeroMemory(login,sizeof(*login));free(login);client->login=NULL;
}
static void color(cairo_t* cr,unsigned rgb) { cairo_set_source_rgb(cr,((rgb>>16)&255)/255.,((rgb>>8)&255)/255.,(rgb&255)/255.); }
static void rect(cairo_t* cr,double x,double y,double w,double h,unsigned rgb) {
 color(cr,rgb);cairo_rectangle(cr,x,y,w,h);cairo_fill(cr);
}
static void text(cairo_t* cr,double x,double y,double size,unsigned rgb,const char* value) {
 color(cr,rgb);cairo_set_font_size(cr,size);cairo_move_to(cr,x,y);cairo_show_text(cr,value);
}
static double scale_for(UINT32 w,UINT32 h) { double a=w/720.,b=h/540.;return a<b?(a<1?a:1):(b<1?b:1); }
static void login_surface_size(const rdpShadowClient* client,UINT32* w,UINT32* h) {
 const BOOL scaled=client->gfxScaleCandidate || client->gfxScaledOutput;
 *w=scaled?client->gfxSourceWidth:freerdp_settings_get_uint32(client->context.settings,FreeRDP_DesktopWidth);
 *h=scaled?client->gfxSourceHeight:freerdp_settings_get_uint32(client->context.settings,FreeRDP_DesktopHeight);
}
BOOL shadow_login_render(rdpShadowClient* client) {
 ShadowLogin* login=login_of(client);if(!login || !login->pending)return TRUE;
 UINT32 w=0,h=0;login_surface_size(client,&w,&h);
 if(!w || !h || w>16384 || h>16384)return FALSE;
 if(!login->surface)login->surface=shadow_surface_new(client->server,0,0,w,h);
 if(!login->surface || !shadow_surface_resize(login->surface,0,0,w,h))return FALSE;
 rdpShadowSurface* surface=login->surface;
 EnterCriticalSection(&surface->lock);
 cairo_surface_t* image=cairo_image_surface_create_for_data(surface->data,CAIRO_FORMAT_RGB24,(int)w,(int)h,(int)surface->scanline);
 cairo_t* cr=cairo_create(image);rect(cr,0,0,w,h,0x101828);
 double scale=scale_for(w,h);cairo_translate(cr,(w-720*scale)/2,(h-540*scale)/2);cairo_scale(cr,scale,scale);
 rect(cr,48,24,624,492,0x1D2939);cairo_select_font_face(cr,"DejaVu Sans",CAIRO_FONT_SLANT_NORMAL,CAIRO_FONT_WEIGHT_NORMAL);
 char hostname[256]={0},title[272];
 if(gethostname(hostname,sizeof(hostname)-1)!=0)(void)snprintf(hostname,sizeof(hostname),"Computer");
 hostname[sizeof(hostname)-1]=0;
 (void)snprintf(title,sizeof(title),"%s login",hostname);
 double titleSize=28;
 cairo_text_extents_t titleExtents;
 cairo_set_font_size(cr,titleSize);cairo_text_extents(cr,title,&titleExtents);
 if(titleExtents.width>544)titleSize*=544/titleExtents.width;
 text(cr,88,87,titleSize,0xF9FAFB,title);
 text(cr,88,120,15,0x98A2B3,"Wellcum away from here");
 text(cr,88,169,15,0xD0D5DD,"Username");
 text(cr,88,263,15,0xD0D5DD,"Password");
 for(unsigned i=0;i<2;i++) {
  double y=i?280:186;
  rect(cr,86,y-2,548,54,login->focus==i?0x53B1FD:0x475467);
  rect(cr,88,y,544,50,0x101828);
  char mask[LOGIN_TEXT_MAX];size_t count=0;
  for(size_t k=0;login->password[k];k++)if(((unsigned char)login->password[k]&0xC0)!=0x80)mask[count++]='*';mask[count]=0;
  cairo_save(cr);cairo_rectangle(cr,100,y+3,520,44);cairo_clip(cr);
  if(login->selectAll && login->focus==i)rect(cr,100,y+8,520,32,0x1849A9);
  text(cr,102,y+33,21,0xF9FAFB,i?mask:login->user);cairo_restore(cr);
 }
 rect(cr,88,357,408,52,0x1570EF);text(cr,251,391,19,0xFFFFFF,"Sign in");
 rect(cr,516,357,116,52,0x344054);text(cr,542,391,18,0xFFFFFF,login->russian?"RU":"EN");
 const BOOL caps=xkb_state_mod_name_is_active(login->state,XKB_MOD_NAME_CAPS,XKB_STATE_MODS_LOCKED)>0;
 if(login->failures)text(cr,88,145,14,0xFDA29B,"Sign-in failed. Check your username and password.");
 else if(caps)text(cr,88,145,14,0xFEC84B,"Caps Lock is on");
 text(cr,88,479,13,0x98A2B3,"И вообще, хули ты тут забыл?");
 BOOL ok=cairo_status(cr)==CAIRO_STATUS_SUCCESS && cairo_surface_status(image)==CAIRO_STATUS_SUCCESS;
 cairo_destroy(cr);cairo_surface_flush(image);cairo_surface_destroy(image);
 RECTANGLE_16 full={0,0,(UINT16)w,(UINT16)h};
 if(!region16_union_rect(&surface->invalidRegion,&surface->invalidRegion,&full))ok=FALSE;
 LeaveCriticalSection(&surface->lock);
 EnterCriticalSection(&client->lock);
 if(!region16_union_rect(&client->invalidRegion,&client->invalidRegion,&full))ok=FALSE;
 LeaveCriticalSection(&client->lock);
 return ok;
}
rdpShadowSurface* shadow_login_surface(rdpShadowClient* client) {
 ShadowLogin* login=login_of(client);
 return login && login->pending?login->surface:(client->inLobby?client->server->lobby:client->server->surface);
}
static char* field(ShadowLogin* login) { return login->focus?login->password:login->user; }
static void clear_field(ShadowLogin* login) { SecureZeroMemory(field(login),LOGIN_TEXT_MAX);login->selectAll=FALSE;login->dirty=TRUE; }
static void backspace(ShadowLogin* login) {
 if(login->selectAll){clear_field(login);return;}
 char* value=field(login);size_t n=strlen(value);if(!n)return;
 do{n--;}while(n && (((unsigned char)value[n]&0xC0)==0x80));
 SecureZeroMemory(value+n,LOGIN_TEXT_MAX-n);login->dirty=TRUE;
}
static void append(ShadowLogin* login,const char* utf8) {
 if(login->selectAll)clear_field(login);
 char* value=field(login);size_t a=strlen(value),b=strlen(utf8);
 if(a+b<LOGIN_TEXT_MAX){memcpy(value+a,utf8,b+1);login->dirty=TRUE;}
}
static BOOL submit(rdpShadowClient* client) {
 ShadowLogin* login=login_of(client);
 if(GetTickCount64()<login->nextTry)return TRUE;
 login->nextTry=GetTickCount64()+3000;
 int result=-1;
 if(login->user[0] && login->password[0] && client->subsystem->Authenticate)
  result=client->subsystem->Authenticate(client->subsystem,client,login->user,"",login->password);
 SecureZeroMemory(login->password,sizeof(login->password));login->selectAll=FALSE;login->surrogate=0;
 if(result<0){login->failures++;login->dirty=TRUE;login->focus=login->user[0]?1:0;WLog_WARN(TAG,"PAM login rejected");return login->failures<10;}
 if(client->subsystem->ClientConnect && !client->subsystem->ClientConnect(client->subsystem,client))return FALSE;
 client->mayView=client->server->mayView;client->mayInteract=client->server->mayInteract;
 client->inLobby=!client->mayView;login->pending=FALSE;login->dirty=TRUE;
 xkb_state_unref(login->state);login->state=NULL;xkb_keymap_unref(login->keymap);login->keymap=NULL;
 /* Optional desktop channels normally start during post-connect.  Starting them
  * after an interactive login re-enters drdynvc on mstsc and can make it resend
  * RDPGFX CapsAdvertise for an already confirmed graphics channel.  Windows then
  * treats the second CapsConfirm as a protocol error.  This private login mode is
  * intentionally screen-and-input only; keep the already-open GFX/DISP channels. */
 UINT32 fullWidth=0,fullHeight=0;login_surface_size(client,&fullWidth,&fullHeight);
 const RECTANGLE_16 full={0,0,(UINT16)fullWidth,(UINT16)fullHeight};
 EnterCriticalSection(&client->lock);BOOL ok=region16_union_rect(&client->invalidRegion,&client->invalidRegion,&full);LeaveCriticalSection(&client->lock);
 WLog_INFO(TAG,"PAM login accepted; desktop access enabled");return ok;
}
BOOL shadow_login_owns_key(const rdpShadowClient* client,UINT16 flags,UINT8 code) {
 const ShadowLogin* login=login_of(client);if(!login)return FALSE;
 size_t index=code+((flags&KBD_FLAGS_EXTENDED)?256u:0u)+((flags&KBD_FLAGS_EXTENDED1)?512u:0u);
 return (login->held[index/8] & (1u<<(index%8)))!=0;
}
BOOL shadow_login_key(rdpShadowClient* client,UINT16 flags,UINT8 code) {
 ShadowLogin* login=login_of(client);if(!login)return TRUE;
 const BOOL up=(flags&KBD_FLAGS_RELEASE)!=0;
 size_t index=code+((flags&KBD_FLAGS_EXTENDED)?256u:0u)+((flags&KBD_FLAGS_EXTENDED1)?512u:0u);
 if(up)login->held[index/8]&=(BYTE)~(1u<<(index%8));
 else login->held[index/8]|=(BYTE)(1u<<(index%8));
 if(!login->pending)return TRUE;
 /* Handle navigation and modifiers locally; no event reaches XTest before PAM succeeds. */
 if(code==0x2A || code==0x36)login->shift=!up;
 if(code==0x38)login->alt=!up;
 if(!up && login->shift && login->alt)return set_layout(login,!login->russian);
 if(flags&(KBD_FLAGS_EXTENDED|KBD_FLAGS_EXTENDED1)) {
  if(!up && code==0x1C)return submit(client);
  if((flags&KBD_FLAGS_EXTENDED) && (code==0x38 || code==0x1D))
   xkb_state_update_key(login->state,code==0x38?108:105,up?XKB_KEY_UP:XKB_KEY_DOWN);
  return TRUE;
 }
 const xkb_keycode_t key=(xkb_keycode_t)code+8;
 xkb_state_update_key(login->state,key,up?XKB_KEY_UP:XKB_KEY_DOWN);
 if(up)return TRUE;
 if(code==0x0F){login->focus^=1;login->selectAll=FALSE;login->dirty=TRUE;return TRUE;}
 if(code==0x1C)return submit(client);
 if(code==0x0E){backspace(login);return TRUE;}
 if(code==0x01){clear_field(login);return TRUE;}
 if(code==0x3A){login->dirty=TRUE;return TRUE;}
 const BOOL ctrl=xkb_state_mod_name_is_active(login->state,XKB_MOD_NAME_CTRL,XKB_STATE_MODS_EFFECTIVE)>0;
 if(ctrl){if(code==0x16)clear_field(login);else if(code==0x1E){login->selectAll=TRUE;login->dirty=TRUE;}return TRUE;}
 char utf8[16]={0};int n=xkb_state_key_get_utf8(login->state,key,utf8,sizeof(utf8));
 if(n>0 && n<(int)sizeof(utf8) && (unsigned char)utf8[0]>=32)append(login,utf8);
 return TRUE;
}
BOOL shadow_login_owns_unicode(const rdpShadowClient* client,UINT16 flags,UINT16 code) {
 const ShadowLogin* login=login_of(client);
 return login && (flags&KBD_FLAGS_RELEASE) && login->unicodeHeld==code;
}
BOOL shadow_login_owns_mouse(const rdpShadowClient* client,UINT16 flags) {
 const ShadowLogin* login=login_of(client);
 return login && login->mouseHeld && (flags&PTR_FLAGS_BUTTON1);
}
BOOL shadow_login_unicode(rdpShadowClient* client,UINT16 flags,UINT16 code) {
 ShadowLogin* login=login_of(client);if(!login)return TRUE;
 if(flags&KBD_FLAGS_RELEASE){if(login->unicodeHeld==code)login->unicodeHeld=0;return TRUE;}
 login->unicodeHeld=code;
 if(!login->pending)return TRUE;
 UINT32 cp=code;
 if(code>=0xD800 && code<=0xDBFF){login->surrogate=code;return TRUE;}
 if(code>=0xDC00 && code<=0xDFFF){if(!login->surrogate)return TRUE;cp=0x10000+(((UINT32)login->surrogate-0xD800)<<10)+(code-0xDC00);}
 login->surrogate=0;
 if(cp==13)return submit(client);if(cp==9){login->focus^=1;login->dirty=TRUE;return TRUE;}if(cp==8){backspace(login);return TRUE;}
 if(cp<32 || cp==127)return TRUE;
 char b[5]={0};
 if(cp<0x80)b[0]=(char)cp;
 else if(cp<0x800){b[0]=(char)(0xC0|(cp>>6));b[1]=(char)(0x80|(cp&63));}
 else if(cp<0x10000){b[0]=(char)(0xE0|(cp>>12));b[1]=(char)(0x80|((cp>>6)&63));b[2]=(char)(0x80|(cp&63));}
 else{b[0]=(char)(0xF0|(cp>>18));b[1]=(char)(0x80|((cp>>12)&63));b[2]=(char)(0x80|((cp>>6)&63));b[3]=(char)(0x80|(cp&63));}
 append(login,b);return TRUE;
}
BOOL shadow_login_mouse(rdpShadowClient* client,UINT16 flags,UINT16 x,UINT16 y) {
 ShadowLogin* login=login_of(client);if(!login)return TRUE;
 if(flags&PTR_FLAGS_BUTTON1)login->mouseHeld=(flags&PTR_FLAGS_DOWN)!=0;
 if(!login->pending)return TRUE;
 if((flags&(PTR_FLAGS_BUTTON1|PTR_FLAGS_DOWN))!=(PTR_FLAGS_BUTTON1|PTR_FLAGS_DOWN))return TRUE;
 UINT32 w=0,h=0;login_surface_size(client,&w,&h);
 double scale=scale_for(w,h),px=(x-(w-720*scale)/2)/scale,py=(y-(h-540*scale)/2)/scale;
 if(px>=88 && px<=632 && py>=186 && py<=236)login->focus=0;
 else if(px>=88 && px<=632 && py>=280 && py<=330)login->focus=1;
 else if(px>=88 && px<=496 && py>=357 && py<=409)return submit(client);
 else if(px>=516 && px<=632 && py>=357 && py<=409)return set_layout(login,!login->russian);
 login->selectAll=FALSE;login->dirty=TRUE;return TRUE;
}
BOOL shadow_login_sync(rdpShadowClient* client,UINT32 flags) {
 ShadowLogin* login=login_of(client);if(!login || !login->pending)return TRUE;
 xkb_mod_index_t caps=xkb_keymap_mod_get_index(login->keymap,XKB_MOD_NAME_CAPS);
 xkb_mod_index_t num=xkb_keymap_mod_get_index(login->keymap,XKB_MOD_NAME_NUM);
 xkb_mod_mask_t locked=0;
 if((flags&KBD_SYNC_CAPS_LOCK) && caps<32)locked|=1u<<caps;
 if((flags&KBD_SYNC_NUM_LOCK) && num<32)locked|=1u<<num;
 xkb_state_update_mask(login->state,0,0,locked,0,0,0);
 login->alt=FALSE;login->shift=FALSE;login->dirty=TRUE;return TRUE;
}
