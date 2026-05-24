#include "mainwindow.h"

#include <QApplication>
#include <QDir>
#include <QSettings>
#include <QTranslator>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName("Qtdlp");
    QCoreApplication::setApplicationName("Qtdlp");

    QSettings settings("Qtdlp", "Qtdlp");
    const QString lang = settings.value("lang", "en").toString();

    auto* translator = new QTranslator(&app);
    translator->setObjectName("appTranslator");
    const QString appDir = QCoreApplication::applicationDirPath();
    const QString fileName = QString("qtdlp_%1.qm").arg(lang);
    const QString i18nPath = QDir(appDir).filePath(QString("i18n/%1").arg(fileName));
    const QString localPath = QDir(appDir).filePath(fileName);

    if (translator->load(i18nPath) || translator->load(localPath)) {
        app.installTranslator(translator);
    }

    MainWindow w;
    w.show();
    return app.exec();
}
