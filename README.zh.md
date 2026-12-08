[English](README.md) | 中文

# NFC 读卡（NFC Reader）

[hakios-alioth](https://github.com/xiongnemo/hakios-alioth)（Redmi K40 / POCO F3 / 小米 Mi 11X 上的 iOS 16.5）用的只读 NFC 读卡器。把卡贴在手机背面，就能看到卡里自己存着的东西：卡号、余额和最近的记录。

它走的是移植版自己的 NFC 驱动：`/dev/hakios-nfc`，内核里给手机上 NXP SN100 芯片写的 NCI 驱动，不经过苹果的 Core NFC。所以只能在这个移植上用，要求 kit 1.8 或更新的版本，或者用 `nfc=2` 启动的内核。

| 卡 | 能看到 |
|---|---|
| 银行卡（EMV：Visa、Mastercard、银联、Amex、JCB、eftpos 等） | 卡上的每个支付应用、卡号（点一下才显示完整）、有效期、持卡人姓名（卡片提供时）、卡内保存的交易记录（卡片有时） |
| 交通联合 | 卡号、有效期、余额、最近 10 笔交易 |
| 日本交通 IC 卡：Suica、ICOCA、PASMO、Kitaca、TOICA、manaca、SUGOCA、nimoca、Hayakaken、PiTaPa | 卡种、余额、最近 20 条记录（金额、每笔之后的余额、站名） |
| Opal | 卡号、余额、本周次数、最后一次刷卡 |
| Myki | 只有卡号：Myki 的余额和行程是加密的 |
| 其他卡 | 技术类型和 ID |

每一类都在手机上用真卡读过。

## 只读

- 不往卡里写任何东西，不要密码。
- 银行卡按终端发起零金额查询的方式读，卡片回的密文不保留。
- 读到的数据不保存、不上传，应用也没有联网权限。
- 上锁的数据（Myki 的余额、受保护的文件、MIFARE Classic 的密钥）不去碰。

## 安装

从 [Releases](https://github.com/xiongnemo/ios-nfc-reader/releases) 下载 `NFCReader-<版本>.ipa`。它没有苹果签名，是给这个移植用的，
移植不需要苹果签名就能装应用。两种装法：

- 放进 kit 的 `assemble` 生成的包里的 `apps` 文件夹（就是有 `启动.bat` / `start.bat` 的那个文件夹）：每次启动时电脑通过局域网装到手机上；
- 在手机上打开「IPA 安装」（IPA Installer）App，填 IPA 的下载地址（或者在 Safari /「文件」里打开 `.ipa` →「共享」→「IPA 安装」）。

移植默认把 iOS 的数据放在内存里，手机上装的应用重启后就没了；放在 `apps` 文件夹里的每次启动都会重新装上。

## 编译

```sh
./build.sh                                                   # macOS，用 Xcode（GitHub Actions 就是这么编的）
CC=xnu-clang SDK=$THEOS/sdks/iPhoneOS16.5.sdk ./build.sh     # 一个面向 iOS、用 ld64 链接的 clang，加一份 iPhoneOS SDK
```

- 需要 Python 3，用来把站名表转换成应用里的 `stations-jp.bin`。
- PATH 上有 `ldid` 时，会给应用做 ad hoc 签名。
- 编好的 IPA 在 `build/`。
- 作者自己在 Windows 10 的 WSL 1（Debian）里编，用 hakios-alioth 的工具链（`source xnu-env.sh` 之后的 `xnu-clang`）和 Theos 的 iPhoneOS 16.5 SDK。

`bash tests/run.sh` 用模拟卡测试卡片库（`lib/`，纯 C），共 109 项，开 ASan 和 UBSan：GitHub Actions 每次编译前在 macOS 上跑，作者在 WSL 1 里跑。`cli/nfcread.c` 是同一个库做成的命令行工具，在手机 shell 里用。

每次推送 GitHub Actions 都会编一次 IPA（作为那次运行的产物保存）；打 `v<版本>` 标签时发布到 Releases，文件名 `NFCReader-<版本>.ipa`。

## 加一种卡

- 每种卡是一个 `lib/reader_*.c`，里面一个 `struct card_reader`，在 `lib/readers.c` 里登记。
- 模块要填哪些内容，见 `lib/card.h`。
- 几种卡共用的部分各有一个头文件：DESFire 卡（各城市）在 `lib/desfire.h`，FeliCa 卡在 `lib/felica.h`，中国各城市的卡在 `lib/pboc.h`。

## 许可

GPL-3.0-or-later（`LICENSE`）。

日本交通 IC 卡的站名来自 Metrodroid 的 Suica 站名表（GPL-3.0-or-later），数据出自 FareBot 和 IC SFCard Fan 的志愿者，英文站名是机器翻译，详见 `data/DATA-NOTICE.md`。

Opal、Myki 和日本交通 IC 卡的数据格式参照 [Metrodroid](https://github.com/metrodroid/metrodroid) 的文档，代码是我们自己写的。
