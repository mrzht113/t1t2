#include <QCheckBox>
#include <QTextCursor>
#include <QImageReader>
#include <QDesktopServices>
#include <QVBoxLayout>
#include <QFileDialog>
#include <QLabel>
#include <QPushButton>
#include <QTextEdit>
#include <QLineEdit>
#include <QWidget>
#include <QApplication>
#include <QtNetwork>
#include <QtConcurrent>
#include <QtEndian>
#include "restore.h"

constexpr int localPort = 45100 + ROLE, peerPort = 45103 - ROLE;
constexpr int chunk = 256 * 1024;
const QString appName = QString("t%1").arg(ROLE);

QString normalizedSuffix(QString value) {
    value = value.trimmed();
    if (value.isEmpty()) return "txt";
    if (value.startsWith('.')) value.remove(0,1);
    static const QRegularExpression valid(R"(\A[A-Za-z0-9][A-Za-z0-9_-]*(?:\.[A-Za-z0-9][A-Za-z0-9_-]*)*\z)");
    if (value.size() > 32 || !valid.match(value).hasMatch()) return {};
    return value;
}

QString receivedName(QString name, char type, const QString &suffix) {
    if (type != 'F' || suffix.isEmpty()) return name;
    if (name.lastIndexOf('.') > 0 && QFileInfo(name).suffix().compare(suffix, Qt::CaseInsensitive) == 0)
        return name;
    int dot = name.lastIndexOf('.');
    if (dot > 0) name.truncate(dot);
    return name + "." + suffix;
}

// Each connection carries one message. Frames use a big-endian byte count.
void check(bool ok) {
    if (!ok) throw QStringLiteral("连接中断、数据无效或文件读写失败");
}

void sendFrame(QTcpSocket &s, const QByteArray &data) {
    quint32 length = qToBigEndian(quint32(data.size()));
    check(s.write(reinterpret_cast<char*>(&length), 4) == 4);
    check(s.write(data) == data.size());
    while (s.bytesToWrite()) check(s.waitForBytesWritten(15000));
}

QByteArray readBytes(QTcpSocket &s, int count) {
    QByteArray result;
    while (result.size() < count) {
        if (!s.bytesAvailable()) check(s.waitForReadyRead(15000));
        auto part = s.read(count - result.size());
        check(!part.isEmpty());
        result += part;
    }
    return result;
}

QByteArray frame(QTcpSocket &s) {
    auto size = qFromBigEndian<quint32>(readBytes(s,4).constData());
    check(size <= chunk + 4096);
    return readBytes(s,size);
}

struct Entry {
    QString text;
    QString picture;
};

Entry transmit(char type, QString value) {
    try {
        QTcpSocket s;
        s.connectToHost(QHostAddress::LocalHost, peerPort);
        if (!s.waitForConnected(3000)) throw QStringLiteral("请先启动对方程序");
        QString note = value;
        if (type == 'T') {
            sendFrame(s, "T" + value.toUtf8());
        } else {
            QFile file(value);
            check(file.open(QIODevice::ReadOnly));
            note = QFileInfo(file).fileName();
            sendFrame(s, QByteArray(1,type) + note.toUtf8());
            QCryptographicHash hash(QCryptographicHash::Sha256);
            qint64 left = file.size();
            while (left > 0) {
                auto data = file.read(qMin<qint64>(left,chunk));
                check(!data.isEmpty());
                left -= data.size();
                hash.addData(data);
                auto packed = qCompress(data, 5);
                check(!packed.isEmpty());
                sendFrame(s, packed.size() < data.size() ? "Z"+packed : "R"+data);
            }
            sendFrame(s, "H"+hash.result());
            note = "已送达文件  " + note;
        }
        check(frame(s) == "OK");
        return {"我  ·  " + note, type == 'I' ? value : QString()};
    } catch (const QString &error) {
        return {"发送失败  ·  "+error, {}};
    }
}

Entry receive(qintptr descriptor, QString suffix) {
    try {
        QTcpSocket s;
        check(s.setSocketDescriptor(descriptor));
        s.setReadBufferSize(chunk*2);
        auto header = frame(s);
        check(header.size() > 1);
        char type = header.at(0);
        QString name = QString::fromUtf8(header.mid(1));
        if (type == 'T') {
            sendFrame(s,"OK");
            return {"对方  ·  "+name,{}};
        }
        check(type == 'F' || type == 'I');
        check(validName(name));
        check(QDir().mkpath(inbox(appName)));
        const auto id = QUuid::createUuid().toString(QUuid::Id128);
        const auto saved = receivedName(name,type,suffix);
        check(validName(saved));
        QTemporaryFile file(inbox(appName)+"/.part-XXXXXX");
        check(file.open());
        QCryptographicHash hash(QCryptographicHash::Sha256);
        for (;;) {
            auto packet = frame(s);
            if (packet.startsWith('H')) {
                check(packet.mid(1) == hash.result());
                break;
            }
            auto data = packet.mid(1);
            if (packet.startsWith('Z')) {
                check(data.size() >= 4 && qFromBigEndian<quint32>(data.constData()) <= chunk);
                data = qUncompress(data);
            } else check(packet.startsWith('R'));
            check(!data.isEmpty() && data.size() <= chunk);
            hash.addData(data);
            check(file.write(data) == data.size());
        }
        check(file.flush());
        QString path;
        {
            // Serialize destination selection across concurrent incoming transfers.
            static QMutex destinations;
            QMutexLocker lock(&destinations);
            QDir dir(inbox(appName));
            QString folder;
            if (dir.exists(saved) || dir.exists(name) || QFileInfo(dir.filePath(saved)).isSymLink()
                || QFileInfo(dir.filePath(name)).isSymLink()) {
                folder = duplicateFolder(id);
                check(dir.mkdir(folder) && dir.cd(folder));
            }
            path = dir.filePath(saved);
            check(file.rename(path));
            if (saved != name && !RenameLog().save(id, {
                    {"role",appName}, {"folder",folder}, {"saved",saved}, {"original",name},
                    {"sha256",hash.result()}, {"time",QDateTime::currentDateTimeUtc()}}))
                throw QStringLiteral("无法保存后缀记录，请检查配置目录权限");
            file.setAutoRemove(false);
        }
        sendFrame(s,"OK");
        return {"收到文件  ·  "+path,type == 'I' ? path : QString()};
    } catch (const QString &error) {
        return {"接收失败  ·  "+error,{}};
    }
}

class Server : public QTcpServer {
public:
    std::function<void(qintptr)> acceptSocket;
    void incomingConnection(qintptr fd) override { acceptSocket(fd); }
};

class Chat : public QWidget {
    Server server;
    QSettings settings{"T1T2", appName};
    QString suffix = normalizedSuffix(settings.value("receiveSuffix").toString());
    QTextEdit *history = new QTextEdit;
    QLineEdit *input = new QLineEdit;
    QThreadPool incoming, outgoing;

    void showEntry(Entry entry) {
        QTextCursor cursor(history->document());
        cursor.movePosition(QTextCursor::End);
        cursor.insertText(QTime::currentTime().toString("HH:mm  ")+entry.text+"\n");
        if (!entry.picture.isEmpty()) {
            QImageReader reader(entry.picture);
            auto size = reader.size();
            if (size.isValid() && qint64(size.width())*size.height() <= 40000000) {
                reader.setScaledSize(size.scaled(260,180,Qt::KeepAspectRatio));
                auto img = reader.read();
                if (!img.isNull()) {
                    cursor.insertImage(img);
                    cursor.insertBlock();
                }
            }
        }
        history->setTextCursor(cursor);
        history->ensureCursorVisible();
    }

    void track(QFuture<Entry> job) {
        auto watcher = new QFutureWatcher<Entry>(this);
        connect(watcher,&QFutureWatcher<Entry>::finished,this,[this,watcher] {
            showEntry(watcher->result());
            watcher->deleteLater();
        });
        watcher->setFuture(job);
    }

    void send(char type, QString value) {
        if (value.trimmed().isEmpty()) return;
        if (type != 'T') showEntry({"正在发送  ·  "+QFileInfo(value).fileName(),{}});
        track(QtConcurrent::run(&outgoing,transmit,type,value));
    }

public:
    Chat() {
        outgoing.setMaxThreadCount(1);
        incoming.setMaxThreadCount(4);
        setWindowTitle(appName+"  |  本机聊天");
        resize(740,500);
        setStyleSheet("QWidget{background:#f2f6fa;color:#183249;font-size:15px}"
                      "QPushButton,QLineEdit,QTextEdit{background:white;border:1px solid #ccdbe6;border-radius:8px;padding:9px}"
                      "QPushButton:hover{background:#def1f2} #send{background:#087970;color:white}");
        auto layout = new QVBoxLayout(this);
        layout->setContentsMargins(18,18,18,18);
        if (suffix.isEmpty()) suffix = "txt";
        auto keep = new QCheckBox("保留原后缀");
        keep->setChecked(settings.value("keepSuffix",false).toBool());
        server.acceptSocket = [this,keep](qintptr fd) {
            track(QtConcurrent::run(&incoming,receive,fd,keep->isChecked() ? QString() : suffix));
        };
        bool ready = server.listen(QHostAddress::LocalHost,localPort);
        layout->addWidget(new QLabel(QString("<b>%1</b>　 本机 127.0.0.1:%2　 对方端口 %3")
                                     .arg(appName).arg(localPort).arg(peerPort)));
        history->setReadOnly(true);
        layout->addWidget(history);
        showEntry({ready ? "已监听  ·  启动另一端即可聊天" : "监听失败  ·  "+server.errorString(),{}});
        auto bar = new QHBoxLayout;
        layout->addLayout(bar);
        auto button = [bar](QString title, auto action) {
            auto b = new QPushButton(title);
            bar->addWidget(b);
            connect(b,&QPushButton::clicked,b,action);
            return b;
        };
        button("文件",[this]{ send('F',QFileDialog::getOpenFileName(this,"发送文件")); });
        button("图片",[this]{ send('I',QFileDialog::getOpenFileName(this,"发送图片",{},"图片 (*.jpg *.jpeg *.png *.bmp *.gif *.webp)")); });
        button("接收目录",[]{
            QDir().mkpath(inbox(appName));
            QDesktopServices::openUrl(QUrl::fromLocalFile(inbox(appName)));
        });
        button("恢复原后缀",[this]{ showRenameLog(this); });
        bar->addStretch();
        bar->addWidget(new QLabel("接收后缀"));
        auto extension = new QLineEdit(suffix);
        extension->setObjectName("receiveSuffix");
        extension->setPlaceholderText("txt");
        extension->setFixedWidth(112);
        extension->setToolTip("回车或移开焦点保存，留空恢复 txt。仅改文件名，图片按钮发送的图片保留原后缀。");
        bar->addWidget(extension);
        bar->addWidget(keep);
        extension->setDisabled(keep->isChecked());
        connect(keep,&QCheckBox::toggled,this,[this,extension](bool checked) {
            extension->setDisabled(checked);
            settings.setValue("keepSuffix",checked);
        });
        connect(extension,&QLineEdit::editingFinished,this,[this,extension] {
            const auto value = normalizedSuffix(extension->text());
            if (value.isEmpty()) {
                showEntry({"后缀无效，仍使用 ." + suffix + "。请输入如 txt、.csv 或 tar.gz 的后缀，最多 32 个字符。",{}});
            } else if (value != suffix) {
                suffix = value;
                settings.setValue("receiveSuffix",suffix);
                showEntry({"新接收的文件将保存为 ." + suffix + "，文件内容保持不变。",{}});
            }
            extension->setText(suffix);
        });
        auto row = new QHBoxLayout;
        layout->addLayout(row);
        input->setPlaceholderText("输入消息，按回车发送");
        row->addWidget(input);
        bar = row;
        auto submit = [this]{ send('T',input->text()); input->clear(); };
        button("  发送  ",submit)->setObjectName("send");
        connect(input,&QLineEdit::returnPressed,this,submit);
        input->setFocus();
    }
};

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    Chat chat;
    chat.show();
    return app.exec();
}
