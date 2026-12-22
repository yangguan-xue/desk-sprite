# 樱花桌宠动作系统同配置基线（PA-01）

- **采集日期**：2026-12-22
- **对应任务**：[TASK-026 PA-01](../../../tasks/026-pet-action-system.md)
- **采集说明**：未修改任何 `firmware/` C 源码或 `sdkconfig`；宿主与 ESP-IDF 输出保存于忽略目录 `firmware/build/pet-actions-baseline/` 和 `firmware/build/sakura-preview/`。后续 `PA-16` 静态预算对比必须使用相同的 `sdkconfig`（以摘要校验）。

## 固定基线数据（供预算工具读取）

```json
{
  "schema_version": 1,
  "task": "PA-01",
  "captured_at": "2026-12-22",
  "git_sha": "dc051af",
  "app_version_label": "dc051af-dirty",
  "idf_version": "ESP-IDF v5.1.2",
  "target": "esp32s3",
  "sdkconfig_sha256": "98d6a5ff06716d532f572b25d43ec8fda5fd895edde9b124ffa5473b5d783cf5",
  "app_bin_bytes": 1131840,
  "app_bin_sha256": "b2624419e463f0dfda3b9d5ec1d41e84f0931f8ed51795d599364a968e1acd20",
  "app_partition_bytes": 3145728,
  "total_image_size_bytes": 1131733,
  "static_iram_used_bytes": 16383,
  "static_iram_remain_bytes": 1,
  "static_diram_used_bytes": 149963,
  "static_diram_remain_bytes": 195893,
  "data_bytes": 19268,
  "bss_bytes": 52320,
  "static_rw_ram_bytes": 71588,
  "flash_text_bytes": 717255,
  "flash_rodata_bytes": 300196,
  "flash_total_bytes": 1017707
}
```

> 说明：静态可写 RAM `static_rw_ram_bytes = data_bytes + bss_bytes`。运行期堆峰值与帧率不在本阶段测量，须由 `PA-18` 在相同仪表与配置下对基线和新应用实测对比。`Used static IRAM` 当前仅余 1 字节，后续新增模块严禁无必要添加 `IRAM_ATTR`。

## 验证命令与结果

1. 宿主统一入口（`ASan + UBSan`，`-Wall -Wextra -Werror -std=c99`）：
   ```sh
   python3 tools/test_sakura_ui.py --cc cc --sanitize
   ```
   - `test_sakura_ui`：通过（额度语义、非法输入、新鲜度、条带边界）
   - `test_alert_scheduler`：通过（4 组用例）
   - `test_touch_gestures`：通过（6 组用例）
   - `sakura_export`：10 种状态 PPM/PNG/720px/拼图/GIF 导出通过

2. 固件构建与体积统计：
   ```sh
   . /Users/liruoxuan/esp/esp-idf/export.sh
   idf.py -C firmware build
   idf.py -C firmware size
   ```
   - 退出码 0；`desk_sprite.bin` `0x114540`（`1131840` 字节），3MiB 应用分区剩余 `64%`。
