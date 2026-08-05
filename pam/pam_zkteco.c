#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <dlfcn.h>
#include <sys/stat.h>
#include <syslog.h>
#include <security/pam_appl.h>
#include <security/pam_modules.h>
#include <security/pam_ext.h>

typedef int (*pfn_ZKFPM_Init)(void);
typedef int (*pfn_ZKFPM_Terminate)(void);
typedef int (*pfn_ZKFPM_GetDeviceCount)(void);
typedef void* (*pfn_ZKFPM_OpenDevice)(int index);
typedef int (*pfn_ZKFPM_CloseDevice)(void* handle);
typedef int (*pfn_ZKFPM_GetParameters)(void* handle, int nParamCode, void* paramValue, void* cbParamValue);
typedef int (*pfn_ZKFPM_AcquireFingerprint)(void* handle, unsigned char* fpImage, unsigned int cbFPImage, unsigned char* fpTemplate, unsigned int* cbTemplate);
typedef void* (*pfn_ZKFPM_DBInit)(void);
typedef int (*pfn_ZKFPM_DBFree)(void* hDBCache);
typedef int (*pfn_ZKFPM_DBMatch)(void* hDBCache, unsigned char* temp1, unsigned int cbTemp1, unsigned char* temp2, unsigned int cbTemp2);

static void safe_msg(pam_handle_t *pamh, const char *msg) {
    struct pam_conv *conv = NULL;
    if (pam_get_item(pamh, PAM_CONV, (const void **)&conv) == PAM_SUCCESS && conv && conv->conv) {
        struct pam_message message;
        const struct pam_message *pmessage = &message;
        struct pam_response *resp = NULL;
        message.msg_style = PAM_TEXT_INFO;
        message.msg = (char *)msg;
        conv->conv(1, &pmessage, &resp, conv->appdata_ptr);
        if (resp) free(resp);
    } else if (isatty(STDERR_FILENO)) {
        write(STDERR_FILENO, msg, strlen(msg));
        write(STDERR_FILENO, "\n", 1);
    }
}

PAM_EXTERN int pam_sm_authenticate(pam_handle_t *pamh, int flags, int argc, const char **argv) {
    openlog("pam_zkteco", LOG_PID | LOG_CONS, LOG_AUTHPRIV);

    if (!pamh) {
        closelog();
        return PAM_AUTH_ERR;
    }

    const char *username = NULL;
    const char *ruser = NULL;
    const char *service = NULL;
    
    pam_get_item(pamh, PAM_SERVICE, (const void **)&service);
    pam_get_item(pamh, PAM_RUSER, (const void **)&ruser);
    pam_get_user(pamh, &username, NULL);

    syslog(LOG_ERR, "==== START pam_sm_authenticate (service=%s, user=%s, ruser=%s) ====", 
           service ? service : "(null)", username ? username : "(null)", ruser ? ruser : "(null)");

    const char *target_user = (ruser && strlen(ruser) > 0) ? ruser : username;
    if (!target_user) {
        closelog();
        return PAM_AUTHINFO_UNAVAIL;
    }

    char tmpl_path[512];
    FILE *f = NULL;

    snprintf(tmpl_path, sizeof(tmpl_path), "/etc/zkteco/templates/%s.tmpl", target_user);
    f = fopen(tmpl_path, "rb");

    if (!f && username) {
        snprintf(tmpl_path, sizeof(tmpl_path), "/etc/zkteco/templates/%s.tmpl", username);
        f = fopen(tmpl_path, "rb");
    }

    if (!f) {
        snprintf(tmpl_path, sizeof(tmpl_path), "/home/%s/.config/zkteco/fingerprint.tmpl", target_user);
        f = fopen(tmpl_path, "rb");
    }

    if (!f) {
        syslog(LOG_ERR, "ERR: template file not found for user %s", target_user);
        closelog();
        return PAM_AUTHINFO_UNAVAIL;
    }

    fseek(f, 0, SEEK_END);
    long tmpl_len = ftell(f);
    fseek(f, 0, SEEK_SET);

    if (tmpl_len <= 0 || tmpl_len > 4096) {
        fclose(f);
        closelog();
        return PAM_AUTHINFO_UNAVAIL;
    }

    unsigned char *enrolled_tmpl = (unsigned char*)malloc(tmpl_len);
    if (!enrolled_tmpl) {
        fclose(f);
        closelog();
        return PAM_AUTHINFO_UNAVAIL;
    }

    if (fread(enrolled_tmpl, 1, tmpl_len, f) != (size_t)tmpl_len) {
        fclose(f);
        free(enrolled_tmpl);
        closelog();
        return PAM_AUTHINFO_UNAVAIL;
    }
    fclose(f);

    // Open ZKTeco SDK shared libraries via system ld.so
    void *hCrypto = dlopen("libcrypto.so.0.9.8", RTLD_NOW | RTLD_GLOBAL);
    void *hUsb    = dlopen("libusb-0.1.so.4",    RTLD_NOW | RTLD_GLOBAL);
    void *hSilk   = dlopen("libsilkidcap.so",   RTLD_NOW | RTLD_GLOBAL);
    void *hLib    = dlopen("libzkfp.so",        RTLD_NOW | RTLD_GLOBAL);

    if (!hLib) {
        syslog(LOG_ERR, "ERR: dlopen libzkfp.so failed: %s", dlerror());
        if (hSilk)   dlclose(hSilk);
        if (hUsb)    dlclose(hUsb);
        if (hCrypto) dlclose(hCrypto);
        free(enrolled_tmpl);
        closelog();
        return PAM_AUTHINFO_UNAVAIL;
    }

    pfn_ZKFPM_Init f_Init = (pfn_ZKFPM_Init)dlsym(hLib, "ZKFPM_Init");
    pfn_ZKFPM_GetDeviceCount f_GetCount = (pfn_ZKFPM_GetDeviceCount)dlsym(hLib, "ZKFPM_GetDeviceCount");
    pfn_ZKFPM_OpenDevice f_Open = (pfn_ZKFPM_OpenDevice)dlsym(hLib, "ZKFPM_OpenDevice");
    pfn_ZKFPM_CloseDevice f_Close = (pfn_ZKFPM_CloseDevice)dlsym(hLib, "ZKFPM_CloseDevice");
    pfn_ZKFPM_GetParameters f_GetParams = (pfn_ZKFPM_GetParameters)dlsym(hLib, "ZKFPM_GetParameters");
    pfn_ZKFPM_AcquireFingerprint f_Acquire = (pfn_ZKFPM_AcquireFingerprint)dlsym(hLib, "ZKFPM_AcquireFingerprint");
    pfn_ZKFPM_DBInit f_DBInit = (pfn_ZKFPM_DBInit)dlsym(hLib, "ZKFPM_DBInit");
    pfn_ZKFPM_DBFree f_DBFree = (pfn_ZKFPM_DBFree)dlsym(hLib, "ZKFPM_DBFree");
    pfn_ZKFPM_DBMatch f_DBMatch = (pfn_ZKFPM_DBMatch)dlsym(hLib, "ZKFPM_DBMatch");

    if (!f_Init || !f_GetCount || !f_Open || !f_Acquire || !f_DBMatch) {
        syslog(LOG_ERR, "ERR: dlsym failed");
        free(enrolled_tmpl);
        closelog();
        return PAM_AUTHINFO_UNAVAIL;
    }

    int init_res = f_Init();
    int count = f_GetCount();
    syslog(LOG_ERR, "SDK Init res=%d, device count=%d", init_res, count);

    if (init_res != 0 || count <= 0) {
        syslog(LOG_ERR, "ERR: Init failed or device count 0");
        free(enrolled_tmpl);
        closelog();
        return PAM_AUTHINFO_UNAVAIL;
    }

    void *hDev = f_Open(0);
    syslog(LOG_ERR, "OpenDevice handle=%p", hDev);
    if (!hDev) {
        free(enrolled_tmpl);
        closelog();
        return PAM_AUTHINFO_UNAVAIL;
    }

    void *hDBCache = f_DBInit ? f_DBInit() : NULL;

    int w = 300, h = 400, cb = 4;
    if (f_GetParams) {
        f_GetParams(hDev, 1, &w, &cb);
        f_GetParams(hDev, 2, &h, &cb);
    }
    if (w <= 0 || w > 2000) w = 300;
    if (h <= 0 || h > 2000) h = 400;

    int img_size = w * h;
    unsigned char *img_buf = (unsigned char*)malloc(img_size);
    if (!img_buf) {
        if (hDBCache && f_DBFree) f_DBFree(hDBCache);
        if (hDev && f_Close) f_Close(hDev);
        free(enrolled_tmpl);
        closelog();
        return PAM_AUTHINFO_UNAVAIL;
    }

    unsigned char live_tmpl[2048];
    
    int timeout_sec = 6;
    if (service && (strstr(service, "lock") || strstr(service, "login") || strcmp(service, "hyprlock") == 0)) {
        timeout_sec = 3600;
    }

    syslog(LOG_ERR, "Starting fingerprint acquisition loop with timeout = %d seconds", timeout_sec);
    safe_msg(pamh, "\n[SLK20R] Place enrolled finger on sensor to unlock...");

    int authenticated = 0;
    time_t start_time = time(NULL);

    while (time(NULL) - start_time < timeout_sec) {
        unsigned int live_tmpl_len = sizeof(live_tmpl);
        int ret = f_Acquire(hDev, img_buf, img_size, live_tmpl, &live_tmpl_len);
        if (ret == 0 && live_tmpl_len > 0) {
            int score = f_DBMatch(hDBCache, enrolled_tmpl, (unsigned int)tmpl_len, live_tmpl, live_tmpl_len);
            syslog(LOG_ERR, "Captured finger touch! Match score = %d", score);
            if (score >= 60) {
                authenticated = 1;
                safe_msg(pamh, "[SLK20R] Fingerprint VERIFIED!\n");
                break;
            }
        }
        usleep(50000);
    }

    free(img_buf);
    free(enrolled_tmpl);
    if (hDBCache && f_DBFree) f_DBFree(hDBCache);
    if (hDev && f_Close) f_Close(hDev);
    closelog();

    return authenticated ? PAM_SUCCESS : PAM_AUTH_ERR;
}

PAM_EXTERN int pam_sm_setcred(pam_handle_t *pamh, int flags, int argc, const char **argv) {
    return PAM_SUCCESS;
}
