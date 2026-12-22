#pragma once

#include <QtCore>
#include <QDialog>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrent>

inline QString inbox(const QString &role) {
    return QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) + "/" + role;
}

inline QString duplicateFolder(const QString &id) {
    return "重复-" + id.left(8);
}

inline bool validName(const QString &name) {
    static const QRegularExpression forbidden(R"([/\\:\x00-\x1f])");
    if (name.isEmpty() || name == "." || name == ".." || name.contains(forbidden)) return false;
#ifdef Q_OS_WIN
    static const QRegularExpression device(R"(^(con|prn|aux|nul|com[1-9]|lpt[1-9]) *(\.|$))",
                                           QRegularExpression::CaseInsensitiveOption);
    if (device.match(name).hasMatch() || name.endsWith(' ') || name.endsWith('.')) return false;
#endif
    return true;
}

// Both programs use the same per-user INI file. QSettings merges independent
// keys across processes. Each transfer has its own key, even for duplicate names.
class RenameLog {
    QSettings store{QSettings::IniFormat, QSettings::UserScope, "T1T2", "renames"};

public:
    RenameLog() { store.setFallbacksEnabled(false); }

    bool save(const QString &id, const QVariantMap &record) {
        store.setValue(id,record);
        store.sync();
        return store.status() == QSettings::NoError;
    }

    QStringList keys() const { return store.childKeys(); }
    QVariantMap get(const QString &id) const { return store.value(id).toMap(); }
};

inline QString restoreFile(const QString &id) {
    RenameLog log;
    auto record = log.get(id);
    const auto role = record.value("role").toString();
    const auto saved = record.value("saved").toString();
    const auto original = record.value("original").toString();
    const auto folder = record.value("folder").toString();
    // Version 1.2 used a filename prefix instead of a separate folder.
    const bool legacy = !record.contains("folder");
    if ((role != "t1" && role != "t2") || !validName(saved) || !validName(original)
        || (legacy && !saved.startsWith(id.left(8) + "_"))
        || (!folder.isEmpty() && (folder != duplicateFolder(id) || !validName(folder)))
        || record.contains("restored"))
        return "记录无效或文件已恢复，请刷新列表。";

    QDir dir(inbox(role));
    if (!folder.isEmpty() && (QFileInfo(dir.filePath(folder)).isSymLink() || !dir.cd(folder)))
        return "找不到原接收目录，或该目录已被替换。";
    const QString source = dir.filePath(saved);
    const QString target = dir.filePath(original);
    QFile file(source);
    if (!QFileInfo(source).isFile() || QFileInfo(source).isSymLink() || !file.open(QIODevice::ReadOnly))
        return "找不到接收文件或无法读取，请确认文件仍在接收目录。";
    if (QFileInfo::exists(target) || QFileInfo(target).isSymLink())
        return "原文件名已被占用。请先移走同名文件，再恢复。";

    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&file) || hash.result() != record.value("sha256").toByteArray())
        return "文件内容与接收时不同，已停止恢复。";
    file.close();
    if (!file.rename(target)) return "恢复失败，请检查文件占用和目录权限。";

    record.insert("restored", QDateTime::currentDateTimeUtc());
    if (!log.save(id,record)) return "文件已恢复，记录更新失败：" + target;
    return "已恢复  ·  " + QDir::toNativeSeparators(target);
}

inline void showRenameLog(QWidget *parent) {
    QDialog dialog(parent);
    dialog.setWindowTitle("恢复原后缀");
    dialog.resize(800,420);
    auto layout = new QVBoxLayout(&dialog);
    layout->addWidget(new QLabel("选择一条记录，在接收目录恢复原文件名和后缀。不会打开文件或覆盖同名文件。"));
    auto list = new QTreeWidget;
    list->setRootIsDecorated(false);
    list->setHeaderLabels({"接收时间","接收端","保存文件名","原文件名","状态"});
    list->header()->setStretchLastSection(false);
    list->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    for (int i : {2,3}) list->header()->setSectionResizeMode(i,QHeaderView::Stretch);
    layout->addWidget(list);
    auto status = new QLabel;
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(status);
    auto controls = new QHBoxLayout;
    layout->addLayout(controls);
    auto refresh = new QPushButton("刷新");
    auto restore = new QPushButton("恢复所选文件");
    auto close = new QPushButton("关闭");
    controls->addWidget(refresh);
    controls->addStretch();
    controls->addWidget(restore);
    controls->addWidget(close);
    close->setDefault(true);
    auto worker = new QFutureWatcher<QString>(&dialog);
    auto reload = [=] {
        list->clear();
        restore->setEnabled(false);
        RenameLog log;
        for (const auto &id : log.keys()) {
            const auto r = log.get(id);
            const auto role = r.value("role").toString();
            const auto folder = r.value("folder").toString();
            const auto saved = (folder.isEmpty() ? QString() : folder + "/") + r.value("saved").toString();
            const auto original = r.value("original").toString();
            const auto time = r.value("time").toDateTime().toLocalTime().toString("yyyy-MM-dd HH:mm:ss");
            const bool done = r.contains("restored");
            auto item = new QTreeWidgetItem(list,{time,role,saved,original,done ? "已恢复" : "待恢复"});
            item->setToolTip(2,saved);
            item->setToolTip(3,original);
            if (!done) item->setData(0,Qt::UserRole,id);
        }
        list->sortItems(0,Qt::DescendingOrder);
        if (!list->topLevelItemCount()) status->setText("暂无记录。仅记录新版接收时发生后缀变化的文件。");
    };
    QObject::connect(list,&QTreeWidget::currentItemChanged,&dialog,[=](QTreeWidgetItem *item) {
        restore->setEnabled(item && item->data(0,Qt::UserRole).isValid() && !worker->isRunning());
        if (item) status->setText(item->text(2) + "  →  " + item->text(3));
    });
    QObject::connect(refresh,&QPushButton::clicked,&dialog,[=]{ status->clear(); reload(); });
    QObject::connect(close,&QPushButton::clicked,&dialog,&QDialog::accept);
    QObject::connect(restore,&QPushButton::clicked,&dialog,[=] {
        const auto id = list->currentItem()->data(0,Qt::UserRole).toString();
        restore->setEnabled(false);
        refresh->setEnabled(false);
        list->setEnabled(false);
        status->setText("正在校验文件内容…");
        worker->setFuture(QtConcurrent::run(restoreFile,id));
    });
    QObject::connect(worker,&QFutureWatcher<QString>::finished,&dialog,[=] {
        list->setEnabled(true);
        refresh->setEnabled(true);
        reload();
        status->setText(worker->result());
    });
    reload();
    dialog.exec();
}
