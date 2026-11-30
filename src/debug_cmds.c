/*
 * Parodius debug-server commands (debug builds only: -DSNESRECOMP_ENABLE_TRACE=ON).
 *
 *   game sa1          the SA-1 CPU's registers, interrupt/message state, MMC banks
 *   game sa1_iram A N bytes of SA-1 internal RAM (I-RAM, $3000-$37FF), hex offsets
 *
 * Uses sa1_debug_view(), a read-only accessor added to our snesrecomp copy
 * (on the parodius branch of our snesrecomp fork). Runs on the debug server's
 * network thread: it only reads, so values can be a moment apart.
 */
#include "debug_cmds.h"

#if SNESRECOMP_TRACE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common_cpu_infra.h"
#include "debug_server.h"
#include "snes/cart.h"
#include "snes/sa1.h"
#include "snes/snes.h"

static int game_command(const char *cmd, const char *args, DebugServerGameSendLine send)
{
    char buf[1400];
    Sa1 *sa1 = (g_snes && g_snes->cart) ? g_snes->cart->sa1 : NULL;
    if (!sa1) return 0;
    Sa1DebugView v;
    sa1_debug_view(sa1, &v);
    if (!strcmp(cmd, "sa1")) {
        snprintf(buf, sizeof buf,
            "{\"pc\":\"%06X\",\"a\":\"%04X\",\"x\":\"%04X\",\"y\":\"%04X\",\"sp\":\"%04X\","
            "\"dp\":\"%04X\",\"db\":\"%02X\",\"p\":\"%02X\",\"e\":%d,\"waiting\":%d,\"stopped\":%d,"
            "\"irq_wanted\":%d,\"nmi_wanted\":%d,"
            "\"ctrl\":{\"reset\":%d,\"ready\":%d,\"irq\":%d,\"nmi\":%d,\"smeg\":\"%X\",\"cmeg\":\"%X\"},"
            "\"flags\":{\"cpu_irq\":%d,\"sa1_irq\":%d,\"timer_irq\":%d,\"dma_irq\":%d,\"sa1_nmi\":%d},"
            "\"enable\":{\"cpu_irq\":%d,\"sa1_irq\":%d,\"timer_irq\":%d,\"dma_irq\":%d},"
            "\"vectors\":{\"reset\":\"%04X\",\"nmi\":\"%04X\",\"irq\":\"%04X\"},"
            "\"mmc\":[\"%c%X\",\"%c%X\",\"%c%X\",\"%c%X\"],"
            "\"instructions\":%llu,\"master_clock\":%llu}",
            v.pc24, v.a, v.x, v.y, v.sp, v.dp, v.db, v.p, v.e, v.waiting, v.stopped,
            v.irq_wanted, v.nmi_wanted,
            v.sa1_reset, v.sa1_ready, v.sa1_irq, v.sa1_nmi, v.smeg, v.cmeg,
            v.cpu_irq_flag, v.sa1_irq_flag, v.timer_irq_flag, v.dma_irq_flag, v.sa1_nmi_flag,
            v.cpu_irq_enable, v.sa1_irq_enable, v.timer_irq_enable, v.dma_irq_enable,
            v.reset_vector, v.nmi_vector, v.irq_vector,
            v.bank_mode[0] ? 'M' : '-', v.bank_select[0], v.bank_mode[1] ? 'M' : '-', v.bank_select[1],
            v.bank_mode[2] ? 'M' : '-', v.bank_select[2], v.bank_mode[3] ? 'M' : '-', v.bank_select[3],
            (unsigned long long)v.instructions, (unsigned long long)v.master_clock);
        send(buf);
        return 1;
    }
    if (!strcmp(cmd, "sa1_iram")) {
        unsigned off = 0, len = 64;
        if (args) sscanf(args, "%x %x", &off, &len);
        if (off >= 0x800) off = 0;
        if (len > 0x800 - off) len = 0x800 - off;
        if (len > 400) len = 400;
        int n = snprintf(buf, sizeof buf, "{\"off\":\"%03X\",\"hex\":\"", off);
        for (unsigned i = 0; i < len; i++) n += snprintf(buf + n, sizeof buf - n, "%02X", v.iram[off + i]);
        snprintf(buf + n, sizeof buf - n, "\"}");
        send(buf);
        return 1;
    }
    return 0;
}

void ParodiusDebugCommandsInit(void)
{
    debug_server_set_game_command_handler(game_command);
}
#else
void ParodiusDebugCommandsInit(void) {}
#endif
