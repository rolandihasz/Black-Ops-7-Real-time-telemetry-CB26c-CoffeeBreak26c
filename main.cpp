#include "mainwindow.h"
#include "databasemanager.h"
#include "logindialog.h"

#include <QApplication>
#include <QLocale>
#include <QTranslator>

int main(int argc, char *argv[])
{
    QCoreApplication::addLibraryPath(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins"));
    QCoreApplication::addLibraryPath(QCoreApplication::applicationDirPath());

    QApplication a(argc, argv);
    QPalette pal = a.palette();
    pal.setColor(QPalette::WindowText, Qt::black);
    pal.setColor(QPalette::Text, Qt::black);
    pal.setColor(QPalette::ButtonText, Qt::black);
    pal.setColor(QPalette::ToolTipText, Qt::black);
    a.setPalette(pal);

    QTranslator translator;
    const QStringList uiLanguages = QLocale::system().uiLanguages();
    for (const QString &locale : uiLanguages) {
        const QString baseName = QStringLiteral("cb26_") + QLocale(locale).name();
        if (translator.load(QStringLiteral(":/i18n/") + baseName)) {
            a.installTranslator(&translator);
            break;
        }
    }

    DatabaseManager dbManager;
    dbManager.openExistingDatabase();

    if (!a.arguments().contains(QStringLiteral("--skip-login"))) {
        LoginDialog loginDialog(&dbManager);
        if (loginDialog.exec() != QDialog::Accepted) {
            return 0;
        }
    }

    MainWindow w;
    w.show();
    return QApplication::exec();
}
