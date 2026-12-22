# t1 与 t2 本机聊天

## 接收后缀

在接收端的“接收后缀”输入框填写 txt、.csv 或 tar.gz 等后缀，按回车或移开焦点保存。留空恢复默认 txt。t1、t2 分别记住设置。

勾选“保留原后缀”可完整保留原文件名。未勾选时，对于通过“文件”发送的内容，接收端替换文件名最后一个后缀，无后缀则追加。只修改文件名，不转换文件内容。通过“图片”发送时保留原后缀。

## 恢复原后缀

在 t1 或 t2 中点击“恢复原后缀”，选中一条待恢复记录，点击“恢复所选文件”。两个程序共用当前系统用户的本机记录，重启后仍可查看。恢复会在文件所在目录改回发送时的完整文件名，不会自动打开或解压文件。

例如，t2 收到的 demo.txt 可以从 t1 或 t2 恢复成 demo.zip。如果存在同名文件，请先移走同名文件。文件已移动、被手动改名或内容校验不一致时，程序会停止恢复。

仅从 v1.2.0 开始记录接收时更换过后缀的文件。旧版文件没有记录。

记录保存在当前用户的 Qt 配置目录 T1T2/renames.ini，包含接收时间、接收端、保存文件名、原文件名、SHA-256 和恢复状态。删除记录后将无法自动恢复。

## Windows x64

[下载 t1t2.zip](https://raw.githubusercontent.com/mrzht113/t1t2/main/dist/t1t2.zip)。解压外层后分别解压 t1.zip 和 t2.zip，运行 t1.exe 和 t2.exe。请保留各自的 DLL 和插件目录。

[单独下载 t1](dist/t1-Windows-x64.zip) · [单独下载 t2](dist/t2-Windows-x64.zip)。分别解压，启动各自的 exe。

[下载 Windows 便携版](https://github.com/mrzht113/t1t2/raw/main/dist/t1t2-Windows-x64.zip)。完整解压后双击 Start.bat，或分别打开 t1.exe 和 t2.exe。已包含 Qt 5.15.2 和 MinGW 运行库。

## Linux
Linux x86-64 发行包在 Debian 13、Qt 5.15.15 上构建，动态链接系统 Qt。Debian 13 可安装运行依赖并在解压目录启动两端。

```sh
sudo apt install libqt5widgets5t64 libqt5network5t64 libqt5concurrent5t64 qt5-image-formats-plugins fonts-noto-cjk
./t1 &
./t2 &
```

t1 监听 127.0.0.1 的 45101 端口，t2 使用 45102。每端开一个实例。回车发送文字，点击“文件”或“图片”选择并发送。图片可在聊天框预览。“接收目录”打开系统下载目录中的 t1 或 t2 子目录。文件名不加前缀。重名文件放入独立的“重复-编号”子目录。

文件按 256 KiB 分块自动压缩，压缩后变大的块直接发送。接收端自动解压，核对 SHA-256 后保存并回执。聊天历史只保存在内存。程序自动接收，未对本机进程做身份验证，仅适用于可信的本机环境。

## 编译

Qt Creator 使用 Qt 5.15 打开 chat.pro 一起构建，或分别打开 t1/t1.pro、t2/t2.pro。两个工程共享根目录 main.cpp，请保留目录结构。Debian 命令行构建方式如下。

```sh
sudo apt install build-essential qtbase5-dev
mkdir build && cd build
qmake ../chat.pro CONFIG+=release
make -j2
./t1/t1 &
./t2/t2 &
```

## 测试

两个程序运行后，在独立空目录中执行 qmake /源码路径/smoke.pro ROLE=1 并运行 make 和 ./smoke，测试向 t2 发送中文、900000 字节文件和 PNG。另建空目录用 ROLE=2 测试反向传输。测试会在当前目录写入 data.bin 和 图.png，可用 cmp 对照接收文件。

另一端启动后，确保其接收后缀为 txt 或 csv，运行 `./smoke --roundtrip sample.zip` 可测试跨端恢复及重名保护。请提供一个小型测试 ZIP。成功时返回 0，接收目录中会保留两个同名的测试 ZIP，分别位于接收目录和重复文件子目录。
