#include <obc_blk.h>
#include <board_config.h>
#include <gzip.h>

#if defined(CONFIG_BOARD_CONFIG_AM62X)
#include <board_config_am62x.h>
#elif defined(CONFIG_BOARD_CONFIG_IMX6ULL)
#include <board_config_imx6ull.h>
#endif

/* 压缩内核临时加载地址（AM62x 使用） */
#define KERNEL_COMP_LOAD_ADDR    0x90000000

static int do_bootk(struct cmd_tbl *cmdtp, int flag, int argc, char *const argv[])
{
    BOARD_ABILITY_TABLE_T *pstAbi = obc_ability_get();
    int iRet = 0;
    char command[256] = {0};
    char kernel_name[32] = {0};
    int slot;

#if defined(CONFIG_BOARD_CONFIG_IMX6ULL)
    int other_slot;
#elif defined(CONFIG_BOARD_CONFIG_AM62X)
    unsigned char *comp_addr;
    unsigned long target_addr;
#endif

    if (!pstAbi) {
        printf("bootk: obc ability table not ready\n");
        return -1;
    }

    printf("bootk: kernel=0x%x, fdt=0x%x\n",
           pstAbi->stBoot.uiImageAddr, pstAbi->stBoot.uiFdtAddr);

#if defined(CONFIG_BOARD_CONFIG_IMX6ULL)
    slot = (OBC_SLOT_B == pstAbi->stBoot.iPartType) ? OBC_SLOT_B : OBC_SLOT_A;

    /*
     * i.MX6ULL 的内核是自解压的 zImage：
     * obc_blk_read_part_by_name() 会校验 OBC 头并把 payload 搬到
     * uiImageAddr，因此直接 bootz 即可，不需要 unzip 或 cp.b。
     */
    sprintf(kernel_name, "kernel%d", slot);
    iRet = obc_blk_read_part_by_name(pstAbi, kernel_name,
                                     pstAbi->stBoot.uiImageAddr);
    if (0 != iRet) {
        other_slot = (OBC_SLOT_A == slot) ? OBC_SLOT_B : OBC_SLOT_A;
        printf("Failed to load %s, try kernel%d\n", kernel_name, other_slot);
        slot = other_slot;
        sprintf(kernel_name, "kernel%d", slot);
        iRet = obc_blk_read_part_by_name(pstAbi, kernel_name,
                                         pstAbi->stBoot.uiImageAddr);
    }

    if (0 != iRet) {
        printf("Failed to load kernel from both slots\n");
        return -1;
    }

    printf("Booting %s from eMMC...\n", kernel_name);
    sprintf(command, "bootz 0x%x - 0x%x",
            pstAbi->stBoot.uiImageAddr, pstAbi->stBoot.uiFdtAddr);
    iRet = run_command(command, 0);
    if (0 != iRet) {
        printf("bootz failed from slot %c\n", 'A' + slot);
        return -1;
    }

    return 0;

#elif defined(CONFIG_BOARD_CONFIG_AM62X)
    /* kernel 与 TEE/U-Boot 使用同一槽位，不允许跨槽位回退。 */
    slot = pstAbi->stBoot.iPartType <= OBC_SLOT_B ? pstAbi->stBoot.iPartType : OBC_SLOT_A;
    sprintf(kernel_name, "kernel%d", slot);
    iRet = obc_blk_read_part_by_name(pstAbi, kernel_name, KERNEL_COMP_LOAD_ADDR);
    if (0 != iRet) {
        printf("Failed to load %s; switching to slot %c for next boot\n",
               kernel_name, 'A' + (slot == OBC_SLOT_A ? OBC_SLOT_B : OBC_SLOT_A));
        obc_slot_switch(slot);
    }

    /* 如果所有 kernel 分区都加载失败 */
    if (0 != iRet)
    {
        printf("Failed to load kernel slot %c\n", 'A' + slot);
        return -1;
    }

    comp_addr = (unsigned char *)KERNEL_COMP_LOAD_ADDR;
    target_addr = pstAbi->stBoot.uiImageAddr;

    /* 检查是否为 gzip 压缩内核 (magic: 0x1f 0x8b) */
    if (comp_addr[0] == 0x1f && comp_addr[1] == 0x8b)
    {
        printf("Compressed kernel (gzip) detected, decompressing to 0x%lx...\n", target_addr);

        /* 使用 U-Boot 的 unzip 命令解压 */
        sprintf(command, "unzip 0x%x 0x%lx", KERNEL_COMP_LOAD_ADDR, target_addr);
        iRet = run_command(command, 0);

        if (iRet != 0)
        {
            printf("Failed to decompress kernel; switching slot for next boot\n");
            obc_slot_switch(slot);
            return -1;
        }

        printf("Kernel decompressed successfully\n");
    }
    else
    {
        printf("Uncompressed kernel detected, copying to 0x%lx...\n", target_addr);

        /* 未压缩内核，直接拷贝 */
        sprintf(command, "cp.b 0x%x 0x%lx 0x2000000", KERNEL_COMP_LOAD_ADDR, target_addr);
        iRet = run_command(command, 0);
        if (iRet != 0) {
            printf("Failed to copy kernel; switching slot for next boot\n");
            obc_slot_switch(slot);
            return -1;
        }
    }

    /* booti 启动内核 */
    sprintf(command, "booti 0x%lx - 0x%x", target_addr, pstAbi->stBoot.uiFdtAddr);
    iRet = run_command(command, 0);
    if (iRet != 0) {
        printf("Kernel boot failed; switching to slot %c for next boot\n",
               'A' + (slot == OBC_SLOT_A ? OBC_SLOT_B : OBC_SLOT_A));
        obc_slot_switch(slot);
        return -1;
    }

    return 0;
#else
    printf("bootk is not implemented for this platform\n");
    return -1;
#endif
}


U_BOOT_CMD(
	bootk, 1, 0, do_bootk,
	"boot kernel from OBC partition",
	"- load kernel0/kernel1 from the active slot and boot it\n"
);
