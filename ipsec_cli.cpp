// ipsec_cli.cpp - talk to android.net.IIpSecService (AIDL) via NDK binder
// tx3 openUdpEncapsulationSocket -> tx1 allocateSecurityParameterIndex -> tx9 createTransform
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <android/binder_ibinder.h>
#include <android/binder_parcel.h>
#include <android/binder_status.h>
#include <dlfcn.h>

static AIBinder* get_service(const char* name) {
    void* h = dlopen("libbinder_ndk.so", RTLD_NOW);
    if (!h) { printf("ERR dlopen binder_ndk: %s\n", dlerror()); return NULL; }
    typedef AIBinder* (*fn_t)(const char*);
    fn_t f = (fn_t)dlsym(h, "AServiceManager_getService");
    if (!f) { printf("ERR dlsym getService\n"); return NULL; }
    return f(name);
}

extern "C" {
binder_status_t AParcel_writeByteArray(AParcel* parcel, const int8_t* array, int32_t length);
bool AIBinder_isRemote(const AIBinder* binder);
bool AIBinder_isAlive(const AIBinder* binder);
}

static AIBinder* g_ipsec;
static AIBinder* g_token;

static void* tok_create(void*) { return NULL; }
static void tok_destroy(void*) {}
static binder_status_t tok_transact(AIBinder*, transaction_code_t, const AParcel*, AParcel*) {
    return STATUS_OK;
}

static bool str_alloc(void* strp, int32_t req, char** buf) {
    if (req < 0) { *buf = NULL; *(char**)strp = NULL; return true; }
    char* b = (char*)calloc(1, (size_t)req + 1);
    *buf = b;
    *(char**)strp = b;
    return true;
}

static int32_t rd_i32(AParcel* p, const char* tag) {
    int32_t v = -12345;
    AParcel_readInt32(p, &v);
    printf("%s=%d\n", tag, v);
    return v;
}

int main() {
    setvbuf(stdout, NULL, _IONBF, 0);
    g_ipsec = get_service("ipsec");
    if (!g_ipsec) { printf("ERR no ipsec service\n"); return 1; }
    printf("ipsec service ok remote=%d alive=%d\n", (int)AIBinder_isRemote(g_ipsec), (int)AIBinder_isAlive(g_ipsec));

    AIBinder_Class* cls = AIBinder_Class_define("df.token", tok_create, tok_destroy, tok_transact);
    AIBinder_Class* cls_ipsec = AIBinder_Class_define("android.net.IIpSecService", tok_create, tok_destroy, tok_transact);
    AIBinder* dummy = AIBinder_new(cls, NULL);
    if (!dummy) { printf("ERR token\n"); return 1; }
    bool as = AIBinder_associateClass(g_ipsec, cls_ipsec);
    printf("assoc=%d getcls=%p\n", (int)as, (void*)AIBinder_getClass(g_ipsec));
    g_token = dummy;

    AParcel *in = NULL, *out = NULL;

    // ---- tx3 openUdpEncapsulationSocket(int port, IBinder binder)
    binder_status_t p3 = AIBinder_prepareTransaction(g_ipsec, &in);
    printf("prep3 st=%d in=%p token=%p\n", (int)p3, (void*)in, (void*)g_token);
    if (p3 != STATUS_OK) { printf("ERR prep3\n"); return 1; }
    AParcel_writeString(in, "android.net.IIpSecService", 25);
    AParcel_writeInt32(in, 0);            // port 0 = pick free
    AParcel_writeStrongBinder(in, g_token);
    binder_status_t st = AIBinder_transact(g_ipsec, 3, &in, &out, 0);
    printf("tx3 status=%d\n", st);
    if (st != STATUS_OK || !out) { printf("ERR tx3 transact\n"); return 1; }
    int32_t e_status = rd_i32(out, "udp.status");
    if (e_status != 0) {
        printf("udp status<0, reading exception string...\n");
        char* msg = NULL;
        AParcel_readString(out, &msg, str_alloc);
        printf("ERR openUdp failed status=%d msg=%s\n", e_status, msg ? msg : "(null)");
        return 1;
    }
    int32_t e_resid  = rd_i32(out, "udp.resourceId");
    int32_t e_port   = rd_i32(out, "udp.port");

    // ---- tx1 allocateSecurityParameterIndex(String dest, int requestedSpi, IBinder b)
    in = NULL; out = NULL;
    if (AIBinder_prepareTransaction(g_ipsec, &in) != STATUS_OK) { printf("ERR prep1\n"); return 1; }
    AParcel_writeString(in, "android.net.IIpSecService", 25);
    AParcel_writeString(in, "127.0.0.1", 9);
    AParcel_writeInt32(in, 0);
    AParcel_writeStrongBinder(in, g_token);
    st = AIBinder_transact(g_ipsec, 1, &in, &out, 0);
    printf("tx1 status=%d\n", st);
    if (st != STATUS_OK || !out) { printf("ERR tx1 transact\n"); return 1; }
    int32_t s_status = rd_i32(out, "spi.status");
    int32_t s_resid  = rd_i32(out, "spi.resourceId");
    int32_t s_spi    = rd_i32(out, "spi.value");
    if (s_status != 0) { printf("ERR allocSpi failed status=%d\n", s_status); return 1; }

    // ---- random AES-256 key
    unsigned char key[32];
    int f = open("/dev/urandom", O_RDONLY);
    if (f < 0 || read(f, key, 32) != 32) { printf("ERR urandom\n"); return 1; }
    close(f);
    printf("aeskey=");
    for (int i = 0; i < 32; i++) printf("%02x", key[i]);
    printf("\n");

    // ---- tx9 createTransform(IpSecConfig c, IBinder b, String callingPackage)
    in = NULL; out = NULL;
    if (AIBinder_prepareTransaction(g_ipsec, &in) != STATUS_OK) { printf("ERR prep9\n"); return 1; }
    AParcel_writeString(in, "android.net.IIpSecService", 25);
    // IpSecConfig.writeToParcel
    AParcel_writeInt32(in, 0);                       // mMode = MODE_TRANSPORT
    AParcel_writeString(in, "127.0.0.1", 9);         // mSourceAddress
    AParcel_writeString(in, "127.0.0.1", 9);         // mDestinationAddress
    AParcel_writeString(in, NULL, 0);                // mNetwork = null (writeParcelable)
    AParcel_writeInt32(in, s_resid);                 // mSpiResourceId
    // mEncryption : IpSecAlgorithm
    AParcel_writeString(in, "android.net.IpSecAlgorithm", 26);
    AParcel_writeString(in, "cbc(aes)", 8);
    AParcel_writeByteArray(in, (const int8_t*)key, 32);
    AParcel_writeInt32(in, 128);
    // mAuthentication : IpSecAlgorithm hmac(sha256) 128
    AParcel_writeString(in, "android.net.IpSecAlgorithm", 26);
    AParcel_writeString(in, "hmac(sha256)", 12);
    AParcel_writeByteArray(in, (const int8_t*)key, 32);
    AParcel_writeInt32(in, 128);
    // mAuthenticatedEncryption = null
    AParcel_writeString(in, NULL, 0);
    AParcel_writeInt32(in, 1);                       // mEncapType = ENCAP_ESPINUDP
    AParcel_writeInt32(in, e_resid);                 // mEncapSocketResourceId
    AParcel_writeInt32(in, e_port);                  // mEncapRemotePort
    AParcel_writeInt32(in, 0);                       // natt keepalive
    AParcel_writeInt32(in, 0);                       // mark value
    AParcel_writeInt32(in, 0);                       // mark mask
    AParcel_writeInt32(in, 0);                       // xfrm if id
    AParcel_writeStrongBinder(in, g_token);
    AParcel_writeString(in, "com.dshwatch", 12);     // callingPackage
    st = AIBinder_transact(g_ipsec, 9, &in, &out, 0);
    printf("tx9 status=%d\n", st);
    if (st != STATUS_OK || !out) { printf("ERR tx9 transact\n"); return 1; }
    int32_t t_status = rd_i32(out, "tr.status");
    int32_t t_resid  = rd_i32(out, "tr.resourceId");
    if (t_status != 0) { printf("ERR createTransform failed status=%d\n", t_status); return 1; }

    printf("OK encap_port=%d spi=%d spi_res=%d transform=%d\n", e_port, s_spi, s_resid, t_resid);
    return 0;
}
