#include "fd_model.h"
#include "fd_protocol.h"
#include "fd_clock.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static FdModel m;
static uint8_t mac_a[8] = {1}, mac_b[8] = {2}, mac_c[8] = {3};
static void registry(void) {
    FD_Init(&m, NULL, 0);
    assert(FD_Register(&m, mac_a, 0x1234, 1, FD_SMOKE, 0, 0));
    assert(FD_Register(&m, mac_b, 0x5678, 2, FD_SMOKE, 0, 0));
    assert(!FD_Register(&m, mac_c, 0x7777, 1, FD_SMOKE, 0, 0));
    assert(!FD_Register(&m, mac_a, 0x7777, 3, FD_BUTTON, 0, 0));
    assert(!FD_Register(&m, mac_c, 0x1234, 3, FD_BUTTON, 0, 0));
    assert(!FD_Register(&m, mac_c, 0, 3, FD_BUTTON, 0, 0));
    assert(!FD_Register(&m, mac_c, 0x8888, 0, FD_BUTTON, 0, 0));
    uint8_t fire[] = {1, 0, 0xFF, 60}, ok[] = {2, 0, 0, 20};
    assert(FD_Report(&m, 0x1234, 1, fire, 1, 1));
    assert(m.fire);
    assert(FD_Report(&m, 0x5678, 1, ok, 2, 2));
    assert(m.fire);
    FD_Acknowledge(&m, true, 3);
    assert(m.fire_muted);
    ok[2] = 0xFF;
    assert(FD_Report(&m, 0x5678, 1, ok, 4, 4));
    assert(!m.fire_muted);
    fire[2] = 0;
    assert(FD_Report(&m, 0x1234, 1, fire, 5, 5));
    assert(m.fire);
    ok[2] = 0;
    assert(FD_Report(&m, 0x5678, 1, ok, 6, 6));
    assert(!m.fire);
    assert(!FD_Report(&m, 0xFFFF, 1, fire, 7, 7));
    assert(FD_Address(&m, mac_a, 0x9999, 8));
    assert(!FD_Report(&m, 0x1234, 1, fire, 9, 9));
    assert(FD_Report(&m, 0x9999, 1, fire, 10, 10));
    FD_Leave(&m, mac_a, 11);
    FD_Tick(&m, 11, 11);
    assert(m.fault && m.nodes[0].reg.id == 1);
    assert(!FD_Report(&m, 0x9999, 1, fire, 12, 12));
    assert(FD_Address(&m, mac_a, 0x2222, 13));
    assert(FD_Report(&m, 0x2222, 1, fire, 14, 14));
    assert(!m.nodes[0].offline);
}
static void timeouts(void) {
    uint32_t boot = 0xFFFFFF00u;
    FD_Init(&m, NULL, boot);
    assert(FD_Register(&m, mac_a, 0x1234, 1, FD_SMOKE, boot, 0));
    assert(FD_Register(&m, mac_b, 0x5678, 2, FD_SOUNDER, boot, 0));
    FD_Tick(&m, boot + APP_SENSOR_TIMEOUT_MS - 1, 0);
    assert(!m.fault);
    FD_Tick(&m, boot + APP_SENSOR_TIMEOUT_MS, 0);
    assert(m.nodes[0].offline && !m.nodes[1].offline);
    FD_Acknowledge(&m, false, 0);
    assert(m.fault_muted);
    FD_Tick(&m, boot + APP_SOUNDER_TIMEOUT_MS, 0);
    assert(m.nodes[1].offline && !m.fault_muted);
    FdSnapshot saved = m.saved;
    FD_Init(&m, &saved, 500);
    assert(!m.nodes[0].address_valid);
    FD_Tick(&m, 501, 0);
    assert(!m.fault);
    for (unsigned i = 0; i < APP_LOG_COUNT + 10; ++i)
        FD_Log(&m, 1, FD_ADDRESS, i);
    assert(m.saved.log_count == APP_LOG_COUNT && m.saved.log_head < APP_LOG_COUNT);
    char json[4096];
    assert(FD_Telemetry(&m, json, sizeof(json)) > 0);
    assert(!strstr(json, "d30_used"));
    assert(FD_TelemetryPage(&m, 0, json, sizeof(json)) > 0);
    assert(!FD_TelemetryPage(&m, 5, json, sizeof(json)));
    assert(!FD_Telemetry(&m, json, 10));
}
static void telemetry_pages(void) {
    FD_Init(&m,NULL,0);
    char json[4096];
    assert(FD_TelemetryPage(&m,0,json,sizeof(json))>0);
    assert(!strstr(json,"_used"));
    for(unsigned i=0;i<APP_NODE_COUNT;++i) {
        uint8_t mac[8]={(uint8_t)(i+1)};
        assert(FD_Register(&m,mac,(uint16_t)(0x1000+i),(uint8_t)(i+1),1,0,0));
    }
    unsigned total=0;
    for(unsigned page=0;page<6;++page) {
        assert(FD_TelemetryPage(&m,page,json,sizeof(json))>0);
        unsigned count=0; const char *cursor=json;
        while((cursor=strstr(cursor,"_used"))) {++count;cursor+=5;}
        assert(count==5);total+=count;
    }
    assert(total==30 && !FD_TelemetryPage(&m,6,json,sizeof(json)));
}
static void protocol(void) {
    E18Parser p = {0};
    uint8_t out[257], d[252];
    memset(d, 0x55, sizeof(d));
    size_t n = E18_Encode(0x80, 4, d, sizeof(d), out, sizeof(out));
    assert(n == 257);
    for (size_t i = 0; i < n; ++i)
        assert(E18_Parse(&p, out[i], 1) == (i == n - 1));
    out[n - 1] ^= 1;
    for (size_t i = 0; i < n; ++i)
        assert(!E18_Parse(&p, out[i], 2));
    assert(p.bad_checksum == 1);
    assert(!E18_Parse(&p, 0x55, 3));
    assert(!E18_Parse(&p, 0, 3));
    assert(p.bad_length == 1);
    assert(!E18_Parse(&p, 0x55, 4));
    assert(!E18_Parse(&p, 255, 4));
    n = E18_Encode(0, 2, NULL, 0, out, sizeof(out));
    assert(n == 5);
    for (size_t i = 0; i < n; ++i)
        assert(E18_Parse(&p, out[i], 200) == (i == n - 1));
    assert(p.timed_out == 1);
    assert(!E18_Encode(0, 2, NULL, 1, out, sizeof(out)));
    assert(!E18_Encode(0, 2, d, 253, out, sizeof(out)));
    /* Noise never indexes outside bounds; a gap recovers the next valid frame. */
    uint32_t rng = 123;
    for (unsigned i = 0; i < 100000; ++i) {
        rng = rng * 1664525u + 1013904223u;
        E18_Parse(&p, (uint8_t)(rng >> 24), 201 + i);
    }
    for (size_t i = 0; i < n; ++i)
        assert(E18_Parse(&p, out[i], 200000) == (i == n - 1));
}
static void clock_test(void) {
    Clock_Tick(1000);
    assert(!Clock_Valid());
    assert(Clock_Stamp() == 0x80000001u);
    assert(!Clock_SetNetwork("+CCLK: \"26/02/30,12:00:00+28\""));
    assert(Clock_SetNetwork("+CCLK: \"26/11/07,12:00:00+28\""));
    char text[32];
    Clock_Format(Clock_Stamp(), text, sizeof(text));
    assert(!strcmp(text, "07/11/26 12:00:00"));
    Clock_Tick(2000);
    Clock_Format(Clock_Stamp(), text, sizeof(text));
    assert(!strcmp(text, "07/11/26 12:00:01"));
    assert(Clock_SetNetwork("+CCLK: \"24/02/29,23:59:59+28\""));
    Clock_Tick(3000);
    Clock_Format(Clock_Stamp(), text, sizeof(text));
    assert(!strcmp(text, "01/03/24 00:00:00"));
}
int main(void) {
    registry();
    timeouts();
    telemetry_pages();
    protocol();
    clock_test();
    puts("PASS: registry, aggregate alarms, MAC remap, timeouts, framing/fuzz, clock, telemetry");
}
