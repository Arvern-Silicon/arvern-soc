//----------------------------------------------------------------------------
//          _    _           Family:    aRVern System IPs
//         / \__/ \          File:      main.c  (bench_lua)
//        /   /\   \         --------------------------------------------
//    ===/   /=========      Copyright: (c) 2026, aRVern-dev
//      /   / RV \   \       Contact:   arvernsilicon@gmail.com
//     /___/______\___\      GitHub:    https://github.com/Arvern-Silicon
//
// SPDX-License-Identifier: BSD-3-Clause
// Full license text is available in the LICENSE file at the repository root.
//----------------------------------------------------------------------------
// A Lua 5.4 benchmark from the SDRAM: four scripts compiled into the image,
// each with its own memory behaviour, run one after the other in one Lua
// state (base, string, table, math and coroutine libraries; no I/O, no os):
//   1 fib      recursive calls (the interpreter's call path: I-side)
//   2 tables   table build and lookups, string keys, a full GC (D-side,
//              pointer chasing)
//   3 strings  string.format, table.concat, gsub (allocation)
//   4 numeric  integer and float loops (the interpreter's dispatch loop)
// Each script prints its result on the TTY; main compares it with the
// expected text and the LED register shows 0x10 + n while script n runs,
// 0x55 when every result matched, 0xE0 | n at the first mismatch or error.
// The simulation build with SIM_PERF brackets each script with the bench's
// events (trace_mark 0x80000000 | n ... 0xC0000000 | n: perf.csv).
//----------------------------------------------------------------------------
#include <stdint.h>
#include <string.h>
#include "tang_board.h"
#include "led_key_sw.h"
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"

volatile uint32_t trace_mark;                // the bench's event marker (perf_marks.v)

lks_t lks;

static char   outbuf[256];
static size_t outlen;

// print() and the error messages go through lua_writestring (luaconf.h:
// fwrite to stdout, _write in syscalls.c): the TTY, and a copy of the
// script's output line for the check
void bench_out(const char *s, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        lks_tty_putc(&lks, s[i]);
        if (outlen < sizeof(outbuf) - 1) outbuf[outlen++] = s[i];
    }
}

static const char *const script[4] = {
    // 1 fib
    "local function fib(n) if n < 2 then return n end return fib(n-1) + fib(n-2) end\n"
    "print('fib', fib(18))\n",
    // 2 tables
    "local t = {}\n"
    "for i = 1, 4000 do t[i] = { i, tostring(i) } end\n"
    "local s = 0\n"
    "for i = 1, 4000, 3 do s = s + t[i][1] + #t[i][2] end\n"
    "local m = {}\n"
    "for i = 1, 1000 do m['k' .. i] = i * 3 end\n"
    "for i = 1, 1000, 7 do s = s + m['k' .. i] end\n"
    "t = nil; m = nil; collectgarbage()\n"
    "print('tables', s)\n",
    // 3 strings
    "local parts = {}\n"
    "for i = 1, 600 do parts[#parts + 1] = string.format('%04d:', i % 1000) end\n"
    "local str = table.concat(parts)\n"
    "local r, n = str:gsub('0(%d)', '<%1>')\n"
    "print('strings', #str, n, #r, r:sub(1, 20))\n",
    // 4 numeric
    "local acc = 0\n"
    "for i = 1, 40000 do acc = (acc + i * i) % 1000003 end\n"
    "local f = 0.0\n"
    "for i = 1, 4000 do f = f + 1.0 / i end\n"
    "print('numeric', acc, string.format('%.6f', f))\n",
};

// The results, from the reference interpreter (lua 5.4.9 on the host)
static const char *const expect[4] = {
    "fib\t2584\n",
    "tables\t2887276\n",
    "strings\t3000\t660\t3660\t<0><1>:<0><2>:<0><3>\n",
    "numeric\t337793\t8.871390\n",
};

static void open_libs(lua_State *L)
{
    static const luaL_Reg libs[] = {
        { LUA_GNAME, luaopen_base }, { LUA_COLIBNAME, luaopen_coroutine }, { LUA_TABLIBNAME, luaopen_table },
        { LUA_STRLIBNAME, luaopen_string }, { LUA_MATHLIBNAME, luaopen_math }, { NULL, NULL }
    };
    for (const luaL_Reg *l = libs; l->func; l++) {
        luaL_requiref(L, l->name, l->func, 1);
        lua_pop(L, 1);
    }
}

static void tty(const char *s) { bench_out(s, strlen(s)); }

int main(void)
{
    lks_init(&lks, BOARD_LKS_BASE);
    tty("bench_lua: " LUA_RELEASE "\n");
    lua_State *L = luaL_newstate();
    if (!L) {
        tty("bench_lua: FAIL no memory\n");
        lks_led_set(&lks, 0xE0u);
        for (;;) ;
    }
    open_libs(L);
    for (unsigned n = 1; n <= 4u; n++) {
        lks_led_set(&lks, 0x10u + n);
        outlen = 0;
#ifdef SIM_PERF
        trace_mark = 0x80000000u | n;
#endif
        int e = luaL_loadstring(L, script[n - 1]);
        if (e == LUA_OK) e = lua_pcall(L, 0, 0, 0);
#ifdef SIM_PERF
        trace_mark = 0xC0000000u | n;
#endif
        if (e != LUA_OK) {
            tty("bench_lua: FAIL error: ");
            tty(lua_tostring(L, -1));
            tty("\n");
            lks_led_set(&lks, 0xE0u | n);
            for (;;) ;
        }
        outbuf[outlen] = 0;
        if (strcmp(outbuf, expect[n - 1]) != 0) {
            tty("bench_lua: FAIL wrong result\n");
            lks_led_set(&lks, 0xE0u | n);
            for (;;) ;
        }
    }
    lua_close(L);
    tty("bench_lua: PASS\n");
    lks_led_set(&lks, 0x55u);
    for (;;) ;
}
