/* uuid-sequential: UuidCreateSequential succeeds, also without a network adapter, where the node of the UUID is random and
 * has the multicast bit (patch rpcrt4-uuid-without-adapter). Run it with and without an adapter. Link with -lrpcrt4
 * -liphlpapi. Prints FAIL lines and a count. */
#include <windows.h>
#include <iphlpapi.h>
#include <rpc.h>
#include <stdio.h>
#include <string.h>

static int failed;
#define CHECK(c, ...) do { if (!(c)) { failed++; printf("FAIL: " __VA_ARGS__); } } while (0)

int main(void)
{
    ULONG size = 0;
    int adapter = GetAdaptersInfo(NULL, &size) == ERROR_BUFFER_OVERFLOW;
    UUID a, b;
    long first = UuidCreateSequential(&a), second = UuidCreateSequential(&b);

    CHECK(first == RPC_S_OK && second == RPC_S_OK, "returned %ld, %ld\n", first, second);
    CHECK(a.Data3 >> 12 == 1 && memcmp(&a, &b, sizeof(a)), "version %d, or the same UUID twice\n", a.Data3 >> 12);
    CHECK(!memcmp(a.Data4 + 2, b.Data4 + 2, 6), "the node changed\n");
    CHECK(adapter || (a.Data4[2] & 1), "no adapter, but node %02x... looks like one\n", a.Data4[2]);
    printf("%d failed (%s adapter)\n", failed, adapter ? "with an" : "no");
    return failed != 0;
}
