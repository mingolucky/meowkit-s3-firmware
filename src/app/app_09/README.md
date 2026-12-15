# MeowKit-S3 · App 09 Infrared

**v1.0.7 开发版**。使用机身方向键、A 和 B。A 确认或发射，B 返回。在扫描页按 B 会停止扫描。万能遥控器从 SD 卡读取码库；无卡仍可学习和试发。保存及管理个人遥控器需要可写的 SD 卡。

## 准备 SD 卡

1. 将项目 [sd files/infrared/universal](<../../../sd files/infrared/universal/>) 中的 `.ir` 文件复制到 SD 卡的 `/infrared/universal/`。例如电视码库的完整路径应为 `/infrared/universal/tv.ir`，卡根目录下无需创建 `sd files` 文件夹。
2. 插卡后进入 Universal Remotes，选择设备分类。显示 SD 表示已读取码库。只复制需要的分类也可以。
3. 更新码库时退出 App 09，安全弹出 SD 卡，再替换相应文件。无需重新编译或刷写固件。保留 `/infrared/remote/` 下的个人遥控器。

## 快速使用

| 入口 | 操作 |
| --- | --- |
| Universal Remotes | 选择设备分类和功能键，按 A 开始扫描。家电响应时按 A 暂停。左右换码，A 试发，下键保存到新遥控器或追加到已有遥控器，上键继续，B 停止。最后一条会停留，上键从头开始。 |
| Learn New Remote | 将原遥控器对准接收口，短按原遥控器按键。左键切换手动 / Easy 命名，右键切换解码模式。收到后按 A 试发，左键重学，右键命名保存。出现匹配时可按下键查看文件。 |
| Saved Remotes | 进入 `remote/` 或已有目录，选择 `.ir` 文件。选中普通键按 A 发射，按住连发，松开后结束当前帧。可用 `+ Add Button` 追加按键，或在 Edit 内重命名、移动、删除。 |
| Learn Power Toggle | 用于开、关是两条不同指令的遥控器。先采集开机码，按右键，再采集关机码，按右键保存为一个按键。也可在已有遥控器内选择 `+ Power Toggle`。 |

- **扫描定位**：暂停会等当前帧完成。左右换码后先按 A 测试再保存。保存的是刚才试发的信号。设备响应有延迟时，可向左回退几条逐个测试。
- **解码方式**：Auto 优先识别协议，无法识别时保留原始时序；Decode 仅接受已识别的信号；RAW 强制记录时序。RAW 默认按 38 kHz、33% 占空比回放，接收头无法测量原遥控器的实际载波。长按原遥控器可能导致采集溢出。
- **命名**：默认选中 Save。按 A 接受建议名称，或用方向键选字符。首次学习默认建立 `/infrared/remote/Remote.ir`，重名时自动编号，可用 Edit → Rename Remote 修改。新学的按键也可用 Easy 提供的常见功能名。
- **匹配**：只比较已保存的同编码、同数据指令。RAW 的微小时序差异也会影响匹配。搜索可随时离开，限时 3 秒、累计最多读取 4 MiB；部分结果不表示已查完所有文件。
- **开关状态**：`Next: ON/OFF` 表示下次要发送的指令，不代表家电实际状态。按 A 只发送一次，发送成功后切换并尝试写回。若家电漏收或用过原遥控器，按右键切换下一条指令。只有一条电源码的遥控器用普通学习即可。

## 文件与兼容性

固件不打包通用码库。优先读取 SD 卡的 `/infrared/universal/`，找不到对应文件时再检查旧目录 `/infrared/assets/`。投影仪优先使用 `projectors.ir`，兼容旧文件名 `projector.ir`。文件缺失时按屏幕提示补齐，损坏时替换对应文件。

个人文件沿用 `IR signals file / Version 1`。标准协议和 RAW 按原格式保存；`encoding: native`、多字节 `state` 和配对电源的 `off_*` 字段是 MeowKit 扩展，旧固件或第三方工具不一定支持。写入采用临时文件和备份；若有遗留的 `.mk-tmp`、`.mk-bak`，先在电脑备份并核对原文件，再恢复正确版本。

## 实机验收

在 VS Code 用 PlatformIO 打开**固件项目根目录**，选择 `esp32s3box`，执行 Build，再用 Upload 刷入测试机。App 09 使用 GPIO 5 接收、GPIO 7 发射，LEDC 通道 0 输出载波。桌面模拟器不验证红外收发。

1. **万能遥控**：无卡进入 Universal Remotes 应提示 SD Required。插入备好码库的卡后进入 TVs → Power，测试暂停、左右选码、试发、恢复、退出；观察背光、按键音是否正常，退出后红外应停止。
2. **普通遥控器**：学习音量键，短按一次、长按两秒再松开。确认无粘键。插卡后保存，断电重启再试发；打开旧版 `.ir` 文件对比。
3. **空调**：分别学习开机、关机和不同温度。确认家电实际模式、温度与原遥控器一致；配对开关连续测试开、关、开，再用右键手动校正。
4. **持久化**：把扫描成功的码追加到已有遥控器，重启确认新旧按键都能使用。用备份卡测试满卡、无卡和损坏文件，确认错误提示可返回、原文件可恢复。
5. **稳定性**：在接收等待、码库加载、连续发射时分别退出再进入。近距离、日常使用距离和偏角各发送 10 次，记录成功次数、家电型号、解码模式和异常步骤。

## 移植来源

本地实现适配了 [@fatoh2 的 #50 红外改动](https://github.com/mingolucky/meowkit-s3-firmware/pull/50)，参考 [PocketRF 收发互斥和停止流程](https://github.com/doskey/PocketRF/blob/main/targets/cp0/furi_hal/furi_hal_infrared.c) 与 [Momentum 的学习和发送流程](https://github.com/Next-Flip/Momentum-Firmware/tree/dev/applications/main/infrared)。载波、按键、显示和存储使用 MeowKit-S3 的 ESP32-S3 平台实现。码库来源见 [NOTICE](assets/NOTICE.md)。
