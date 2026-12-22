#define main chatMain
#include "main.cpp"
#undef main

// Use a unique name so this test never renames an existing user transfer.
int roundTrip(const QString &sample) {
    QTemporaryDir temp;
    const QString name = "恢复测试-" + QUuid::createUuid().toString(QUuid::Id128) + ".zip";
    const QString path = temp.filePath(name);
    const QString peer = ROLE == 1 ? "t2" : "t1";
    if (!temp.isValid() || !QFile::copy(sample,path)) return 2;
    for (int i = 0; i < 2; ++i)
        if (!transmit('F',path).text.startsWith("我")) return 3;
    QSet<QString> directories;
    RenameLog log;
    for (const auto &id : log.keys()) {
        const auto record = log.get(id);
        if (record.value("original") != name || record.value("role") != peer) continue;
        const QString folder = record.value("folder").toString();
        QDir dir(inbox(peer));
        if (!folder.isEmpty() && (folder != duplicateFolder(id) || !dir.cd(folder))) return 9;
        directories.insert(folder);
        const auto saved = record.value("saved").toString();
        if (QFileInfo(saved).completeBaseName() != QFileInfo(name).completeBaseName()) return 10;
        const auto source = dir.filePath(saved);
        const auto target = dir.filePath(name);
        QFile conflict(target);
        if (!conflict.open(QIODevice::NewOnly | QIODevice::WriteOnly)) return 4;
        conflict.close();
        restoreFile(id);
        if (!QFile::exists(source) || conflict.size() != 0 || !conflict.remove()) return 5;
        qInfo() << restoreFile(id);
        QFile restored(target), original(path);
        if (QFile::exists(source) || !restored.open(QIODevice::ReadOnly)
            || !original.open(QIODevice::ReadOnly) || !RenameLog().get(id).contains("restored")) return 6;
        if (restored.readAll() != original.readAll()) return 7;
    }
    return directories.contains(QString()) && directories.size() == 2 ? 0 : 8;
}

int main(int argc, char **argv) {
    QApplication app(argc,argv);
    if (argc == 3 && app.arguments().at(1) == "--roundtrip")
        return roundTrip(app.arguments().at(2));
    check(normalizedSuffix("") == "txt");
    check(normalizedSuffix(" .csv ") == "csv");
    check(normalizedSuffix("../bad").isEmpty());
    check(receivedName("report.v2.bin",'F',"txt") == "report.v2.txt");
    check(receivedName("data",'F',"tar.gz") == "data.tar.gz");
    check(receivedName("文档.zip",'F',{}) == "文档.zip");
    check(receivedName("a.TXT",'F',"txt") == "a.TXT");
    check(receivedName("图.png",'I',"txt") == "图.png");
    QImage img(20,20,QImage::Format_RGB32);
    img.fill(Qt::blue);
    check(img.save("图.png"));
    QFile file("data.bin");
    check(file.open(QIODevice::WriteOnly));
    file.write(QByteArray(900000,'a'));
    file.close();
    for (auto pair : QList<QPair<char,QString>>{{'T',"你好"},{'F',"data.bin"},{'I',"图.png"}}) {
        auto entry = transmit(pair.first,pair.second);
        qInfo() << entry.text;
        if (!entry.text.startsWith("我")) return 1;
    }
}
