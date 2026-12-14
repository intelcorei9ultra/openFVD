/*
#    FVD++, an advanced coaster design tool for NoLimits
#    Copyright (C) 2012-2015, Stephan "Lenny" Alt <alt.stephan@web.de>
#
#    This program is free software: you can redistribute it and/or modify
#    it under the terms of the GNU General Public License as published by
#    the Free Software Foundation, either version 3 of the License, or
#    (at your option) any later version.
#
#    This program is distributed in the hope that it will be useful,
#    but WITHOUT ANY WARRANTY; without even the implied warranty of
#    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
#    GNU General Public License for more details.
#
#    You should have received a copy of the GNU General Public License
#    along with this program. If not, see <http://www.gnu.org/licenses/>.
*/

#include <QApplication>
#include <QtDebug>
#include <QFile>
#include <QTextStream>
#include <QDir>
#include <QStandardPaths>
#include <QDialog>
#include <QIcon>
#include <QTabWidget>
#include <QTreeWidgetItem>
#include <QImage>
#include <QTimer>
#include "trackmesh.h"
#include "optionsmenu.h"
#include "mainwindow.h"
#include "lenassert.h"
#include "theme.h"
#include "trackwidget.h"
#include "graphwidget.h"

QApplication* application;

#ifdef Q_OS_MAC
#include "osx/NSApplicationMain.h"
#endif

// fvd.log lives in the per-user data folder; the program folder is read-only
// once installed.
static QByteArray logPath;

void myMessageHandler(QtMsgType type, const QMessageLogContext &, const QString &msg)
{
    FILE* log = fopen(logPath.constData(), "a");
    if(!log) {
        fprintf(stderr, "%s\n", msg.toLocal8Bit().constData());
        if(type == QtFatalMsg) abort();
        return;
    }

    QByteArray localMsg = msg.toLocal8Bit();
    switch (type) {
    case QtDebugMsg:
        printf("%s\n", localMsg.constData());
        fprintf(log, "%s\n", localMsg.constData());
        //printf("Debug: %s (%s:%u, %s)\n", localMsg.constData(), context.file, context.line, context.function);
        //fprintf(log, "Debug: %s (%s:%u, %s)\n", localMsg.constData(), context.file, context.line, context.function);
        break;
    case QtWarningMsg:
        printf("%s\n", localMsg.constData());
        fprintf(log, "%s\n", localMsg.constData());
        //printf("Debug: %s (%s:%u, %s)\n", localMsg.constData(), context.file, context.line, context.function);
        //fprintf(log, "Warning: %s (%s:%u, %s)\n", localMsg.constData(), context.file, context.line, context.function);
        break;
    case QtCriticalMsg:
        printf("%s\n", localMsg.constData());
        fprintf(log, "%s\n", localMsg.constData());
        //printf("Debug: %s (%s:%u, %s)\n", localMsg.constData(), context.file, context.line, context.function);
        //fprintf(log, "Critical: %s (%s:%u, %s)\n", localMsg.constData(), context.file, context.line, context.function);
        break;
    case QtFatalMsg:
        printf("%s\n", localMsg.constData());
        fprintf(log, "%s\n", localMsg.constData());
        //printf("Debug: %s (%s:%u, %s)\n", localMsg.constData(), context.file, context.line, context.function);
        //fprintf(log, "Fatal: %s (%s:%u, %s)\n", localMsg.constData(), context.file, context.line, context.function);
        abort();
    }
    fflush(stdout);
    fclose(log);
}

// Developer option --grab-ui: saves images of the main window in its different
// states and of every dialog, without showing any of them.
class HideDialogs : public QObject
{
public:
    bool eventFilter(QObject* object, QEvent* event) override
    {
        QDialog* dialog = event->type() == QEvent::Polish ? qobject_cast<QDialog*>(object) : NULL;
        if(dialog) dialog->setAttribute(Qt::WA_DontShowOnScreen);
        return false;
    }
};

static void grabUi(MainWindow& w, const QString& folder)
{
    HideDialogs hider;
    qApp->installEventFilter(&hider);
    QDir().mkpath(folder);
    const auto save = [&](QWidget& widget, const QString& name) {
        QCoreApplication::processEvents();
        const bool ok = widget.grab().save(folder + "/" + name + ".png");
        fprintf(stderr, ok ? "saved %s\n" : "could not save %s\n", qPrintable(name));
    };

    save(w, "project");
    const QList<trackHandler*> tracks = w.getTrackList();
    if(tracks.isEmpty()) return;
    trackWidget* panel = tracks[0]->trackWidgetItem;
    track* data = tracks[0]->trackData;
    w.openTab(tracks[0]);
    if(data->lSections.isEmpty()) {
        for(secType type : { straight, curved, forced, geometric }) panel->addSection(type);
    }
    save(w, "track");
    panel->setSelection(-1);    // the anchor
    save(w, "section-anchor");
    QList<int> seen;
    for(int i = 0; i < data->lSections.size(); ++i) {
        const int type = data->lSections[i]->type;
        if(seen.contains(type)) continue;
        seen.append(type);
        panel->setSelection(i);
        tracks[0]->graphWidgetItem->changeSelection(data->lSections[i]->rollFunc->funcList[0]);
        tracks[0]->graphWidgetItem->selectionChanged();
        save(w, QString("section-%1").arg(type));
    }

    QMetaObject::invokeMethod(panel, "on_smoothButton_released");
    tracks[0]->listItem->setSelected(true);
    QMetaObject::invokeMethod(w.project, "on_propertyButton_released");
    QMetaObject::invokeMethod(&w, "on_actionExportAs_triggered");
    QMetaObject::invokeMethod(&w, "on_actionExport_Model_As_triggered");
    w.on_actionConversion_Panel_triggered();
    w.on_actionOptions_triggered();
    for(QWidget* widget : QApplication::topLevelWidgets()) {
        if(widget->isVisible() && qobject_cast<QDialog*>(widget)) {
            save(*widget, widget->objectName());
            if(QTabWidget* pages = widget->findChild<QTabWidget*>()) {
                pages->setCurrentIndex(1);
                save(*widget, widget->objectName() + "-2");
            }
        }
    }
}

int main(int argc, char *argv[])
{
    application = new QApplication(argc, argv);
    // Fixes the per-user folders (settings, log, autosave) whatever the
    // executable is called by a package.
    QCoreApplication::setApplicationName("FVD");
    QApplication::setWindowIcon(QIcon(":/fvd.ico"));
#ifndef Q_OS_MAC
    const QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(dataDir);
    // A --grab run must not overwrite the log of an FVD++ that is open.
    const bool grabbing = QCoreApplication::arguments().contains("--grab")
                          || QCoreApplication::arguments().contains("--grab-ui");
    logPath = QFile::encodeName(dataDir + (grabbing ? "/fvd-grab.log" : "/fvd.log"));

    FILE* log = fopen(logPath.constData(), "w");
    if(log) {
        fprintf(log, "FVD++ v0.77 Logfile\n");
        fclose(log);
    }
    qInstallMessageHandler(myMessageHandler);
#endif

    // Developer options (not shown anywhere): render one frame of a project to
    // an image without showing a window, e.g.
    //   FVD.exe track.fvd --grab out.png --shadows 1 --track-style :/track_styles/... --camera x,y,z,tx,ty,tz
    // or an image of the main window and of every dialog:
    //   FVD.exe track.fvd --grab-ui folder --theme nord
    QString uiFolder, uiTheme;
    QString projectFile, grabFile, grabStyle, grabClearance, grabCamera;
    int grabShadows = -1, grabWidth = 1280, grabHeight = 720;
    const QStringList args = QCoreApplication::arguments();
    for(int i = 1; i < args.size(); ++i) {
        const QString& a = args[i];
        const bool hasValue = i+1 < args.size();
        if(a == "--grab" && hasValue) grabFile = args[++i];
        else if(a == "--grab-ui" && hasValue) uiFolder = args[++i];
        else if(a == "--theme" && hasValue) uiTheme = args[++i];
        else if(a == "--shadows" && hasValue) grabShadows = args[++i].toInt();
        else if(a == "--track-style" && hasValue) grabStyle = args[++i];
        else if(a == "--clearance" && hasValue) grabClearance = args[++i];
        else if(a == "--camera" && hasValue) grabCamera = args[++i];
        else if(a == "--size" && hasValue) {
            const QStringList wh = args[++i].split('x');
            if(wh.size() == 2) { grabWidth = wh[0].toInt(); grabHeight = wh[1].toInt(); }
        }
        else if(a.endsWith(".fvd", Qt::CaseInsensitive)) projectFile = a;
    }
    MainWindow::quietMode = !grabFile.isEmpty() || !uiFolder.isEmpty();

    MainWindow w;
    if(MainWindow::quietMode) {
        w.setAttribute(Qt::WA_DontShowOnScreen);
        w.resize(grabWidth, grabHeight);
    }
    w.show();
    if(!projectFile.isEmpty()) {
        qDebug("starting FVD++ with project %s", qPrintable(projectFile));
        w.loadProject(projectFile);
    }

    if(MainWindow::quietMode) {
        extern glViewWidget* glView;
        if(grabShadows >= 0) w.mOptions->shadowQuality = grabShadows;
        for(trackHandler* t : w.getTrackList()) {
            if(!grabStyle.isEmpty()) t->trackData->customStyle = grabStyle;
            if(!grabClearance.isEmpty()) t->trackData->clearanceStyle = grabClearance;
            if(!grabStyle.isEmpty() || !grabClearance.isEmpty()) {
                t->mMesh->buildMeshes(0);
                t->trackData->hasChanged = true;
            }
        }
        const QStringList c = grabCamera.split(',');
        if(c.size() == 6) {
            glView->setCamera(glm::vec3(c[0].toFloat(), c[1].toFloat(), c[2].toFloat()),
                              glm::vec3(c[3].toFloat(), c[4].toFloat(), c[5].toFloat()));
        } else {
            glView->frameAllTracks();
        }
        if(!uiFolder.isEmpty()) {
            if(!uiTheme.isEmpty()) Theme::apply(Theme::fromKey(uiTheme));
            QTimer::singleShot(1500, [&w, uiFolder]() { grabUi(w, uiFolder); QCoreApplication::exit(0); });
        }
        else QTimer::singleShot(1500, [grabFile]() {
            const QImage image = glView->grabFramebuffer();
            const bool ok = !image.isNull() && image.save(grabFile);
            fprintf(stderr, ok ? "saved %s\n" : "could not save %s\n", qPrintable(grabFile));
            QCoreApplication::exit(ok ? 0 : 1);
        });
    }


#ifdef Q_OS_MAC
    return OwnNSApplicationMain(argc, (const char **)argv);
#else
    return application->exec();
#endif
}
