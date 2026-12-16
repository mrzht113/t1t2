#define main chatMain
#include "main.cpp"
#undef main

int main(int argc, char **argv) {
    QApplication app(argc,argv);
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
