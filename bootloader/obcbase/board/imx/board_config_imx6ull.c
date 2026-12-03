


#include <board_config_imx6ull.h>
#include <obc_blk.h>
#include <asm/global_data.h>
#include <mmc.h>

DECLARE_GLOBAL_DATA_PTR;

#if CURRENT_UBOOT_VERSION >= UBOOT_VERSION(2024, 10, 0)
struct blk_desc *get_blk_dev(const char *ifname, int dev)
{
    return blk_get_devnum_by_type(blk_get_devtype(ifname), dev);
}
#endif
int imx6ull_board_hw_init(BOARD_ABILITY_TABLE_T *pstAbi)
{
    /* 启动设备编号获取 */
#if CURRENT_UBOOT_VERSION >= UBOOT_VERSION(2024, 10, 0)
    int bootdev = mmc_get_env_dev();
#else
    int bootdev = 1;//mmc_get_env_dev();
#endif

    /* 1# 启动设备内容获取 */
    pstAbi->stBoot.iMediaId = bootdev;
    if (CONFIG_IMX6ULL_DEV_SD == bootdev)
        pstAbi->stBoot.iBootMedia = BOARD_ABILITY_DEV_SD;
    else if (CONFIG_IMX6ULL_DEV_EMMC == bootdev)
        pstAbi->stBoot.iBootMedia = BOARD_ABILITY_DEV_EMMC;

    /* 2# EMMC控制器信息 */
    pstAbi->stBlk.iRdSize = 512;

    /*
     * 注意：必须 mmc_init() 之后 mmc_get_blk_desc() 才有正确的 lba。
     * 否则 block_dev.lba 为 0，会出现
     * "MMC: block number 0x401 exceeds max(0x0)"。
     */
    {
        struct mmc *mmc = find_mmc_device(bootdev);

        if (NULL == mmc)
        {
            printf("imx6ull_board_hw_init: mmc device %d not found\n", bootdev);
            pstAbi->stBlk.pstBlkDev = NULL;
        }
        else
        {
            if (0 != mmc_init(mmc))
                printf("imx6ull_board_hw_init: mmc_init(%d) failed\n", bootdev);

            /* OBC 分区都在 eMMC 用户数据区（hwpart 0） */
            blk_select_hwpart_devnum(UCLASS_MMC, bootdev, 0);
            pstAbi->stBlk.pstBlkDev = mmc_get_blk_desc(mmc);
        }
    }

    if (NULL == pstAbi->stBlk.pstBlkDev)
        printf("imx6ull_board_hw_init blkdev error\n");

    /* obc_blk_read_part_by_name() 通过这个全局变量读块设备 */
    gstBlkDev = pstAbi->stBlk.pstBlkDev;

    /* 3# 启动地址 */
    pstAbi->stBlk.def_fdt = CONFIG_IMX6ULL_FDT_DEVADDR;
    pstAbi->stBoot.uiFdtAddr = CONFIG_IMX6ULL_HEX_FDT_ADDR;
    pstAbi->stBoot.uiImageAddr = CONFIG_IMX6ULL_HEX_KERNEL_ADDR;
    pstAbi->stBoot.uiTmpAddr = 0x84000000;

    return 0;
}

/* 环境变量初始化 */
int imx6ull_board_env_init(BOARD_ABILITY_TABLE_T *pstAbi)
{
    //if (env_read("fdt_addr"))
    {
        env_set("ipaddr", "192.168.1.140");
        env_set("netmask", "255.255.255.0");
        env_set("gatewayip", "192.168.1.1");
        env_set("serverip", "192.168.1.102");

        env_set("fdt_addr", CONFIG_IMX6ULL_STR_FDT_ADDR);
        env_set("loadaddr", CONFIG_IMX6ULL_STR_KERNEL_ADDR);

        env_set("mmcdev", "0");
        env_set("mmcpart", "1");

        env_set("bootdelay", "1");
    }


    if (BOARD_ABILITY_DEV_SD == pstAbi->stBoot.iBootMedia)
    {
        env_set("loadimage", "fatload mmc ${sddev}:${sdpart} ${loadaddr} ${image}");
        env_set("sdboot", "run loadimage;bootz ${loadaddr} - ${fdt_addr}");
        env_set("bootcmd", "run sdboot");
    }
    else if (BOARD_ABILITY_DEV_EMMC == pstAbi->stBoot.iBootMedia)
    {
        env_set("mmcboot", "bootk");
        env_set("bootcmd", "run mmcboot");
    }

    env_save();

    return 0;
}

/*
 * 控制 DTB 里没有 obc-emmc 分区表时的兜底表。
 * 偏移和大小必须与 uboot/arch/arm/dts/imx6ul-14x14-evk.dtsi
 * 里的 partitions 节点保持一致。
 */
static void imx6ull_board_default_parts(BOARD_ABILITY_TABLE_T *pstAbi)
{
    BOARD_ABILITY_BLK_PARTS_T *pstParts = pstAbi->stBlk.stParts_mmc;
    int i = 0;

#define IMX6ULL_ADD_PART(part_name, part_offset, part_size) do { \
        memset(&pstParts[i], 0, sizeof(pstParts[i])); \
        strncpy(pstParts[i].lable, (part_name), \
                sizeof(pstParts[i].lable) - 1); \
        pstParts[i].addr = (part_offset); \
        pstParts[i].size = (part_size); \
        i++; \
    } while (0)

    IMX6ULL_ADD_PART("mbr",     0x00000000, 0x00040000);
    IMX6ULL_ADD_PART("sysflag", 0x00040000, 0x00040000);
    IMX6ULL_ADD_PART("fdt0",    0x00080000, 0x00080000);
    IMX6ULL_ADD_PART("fdt1",    0x00100000, 0x00080000);
    IMX6ULL_ADD_PART("kernel0", 0x00200000, 0x01000000);
    IMX6ULL_ADD_PART("kernel1", 0x01200000, 0x01000000);
    IMX6ULL_ADD_PART("rootfs0", 0x02200000, 0x04000000);
    IMX6ULL_ADD_PART("rootfs1", 0x06200000, 0x04000000);
    IMX6ULL_ADD_PART("appfs0",  0x0A200000, 0x04000000);
    IMX6ULL_ADD_PART("appfs1",  0x0E200000, 0x04000000);

#undef IMX6ULL_ADD_PART

    pstAbi->stBlk.iPartCount_mmc = i;
}

int imx6ull_board_fdt_init(BOARD_ABILITY_TABLE_T *pstAbi)
{
    int iRet = 0;
    void *fdt_addr = (void *)CONFIG_IMX6ULL_HEX_FDT_ADDR;

    /*
     * 1# 先用 U-Boot 自己的控制 DTB 建立完整分区表。
     * 控制 DTB 来自 uboot/arch/arm/dts/imx6ul-14x14-evk.dtsi，
     * 里面有 obc-emmc 节点和 fdt0/fdt1/kernel0/kernel1 等分区，
     * 这样 upfdt/upkernel 在执行时就能按名字找到目标分区。
     */
    obc_blk_parse_fdt(CONFIG_IMX6ULL_EMMC_HOST_NAME, gd->fdt_blob, pstAbi);

    /* 控制 DTB 异常时使用内置兜底表，保证烧录命令仍然可用 */
    if (0 == pstAbi->stBlk.iPartCount_mmc)
    {
        imx6ull_board_default_parts(pstAbi);
        printf("obc partitions not found in control DTB, use built-in table\n");
    }

    /*
     * 2# 尝试从 fdt0 分区加载给内核用的 DTB。
     * 首次烧录时 fdt0 还是空的，这里失败是正常的；
     * 分区表已经建立，upfdt 可以继续把 DTB 写进去。
     */
    iRet = obc_fdt_load_to_mem(pstAbi, CONFIG_IMX6ULL_STR_FDT_ADDR,
                               CONFIG_IMX6ULL_FDT0_NAME);
    if (0 != iRet)
    {
        printf("fdt0 is empty, skip loading kernel DTB\n");
        return 0;
    }

    if (fdt_check_header(fdt_addr) != 0)
    {
        printf("Error: Invalid device tree header in fdt0\n");
        return -1;
    }

    /*
     * 不从加载的 DTB 重新解析分区表：控制 DTB 的表已经是权威来源，
     * 重复解析会往 stParts_mmc 里追加重复项。
     */
    return 0;
}

int imx6ull_board_args_init(BOARD_ABILITY_TABLE_T *pstAbi)
{
    /* 设置启动的bootargs参数，包含console、mmcblk */
    if (BOARD_ABILITY_DEV_SD == pstAbi->stBoot.iBootMedia)
    {
        obc_bootargs_set(pstAbi, CONFIG_IMX6ULL_EMMC_DEV_NAME,
                         CONFIG_IMX6ULL_BOOTARGS_SD);
    }
    else
    {
        /* iPartType 为 1 时表示 B 槽，其余情况使用 A 槽 */
        char *emmc_bootargs = (1 == pstAbi->stBoot.iPartType) ?
                              CONFIG_IMX6ULL_BOOTARGS_EMMC_B :
                              CONFIG_IMX6ULL_BOOTARGS_EMMC_A;

        obc_bootargs_set(pstAbi, CONFIG_IMX6ULL_EMMC_DEV_NAME, emmc_bootargs);
    }

    return 0;
}

BOARD_CONFIG_TABLE_T g_imx6ull_board = {
    .board_hw_init          = imx6ull_board_hw_init,
    .board_env_init         = imx6ull_board_env_init,
    .board_fdt_init         = imx6ull_board_fdt_init,
    .board_args_init        = imx6ull_board_args_init,
};


