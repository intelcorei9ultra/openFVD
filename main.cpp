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
#include <QImage>
#include <QTimer>
#include "trackmesh.h"
#include "optionsmenu.h"
#include "mainwindow.h"
#include "lenassert.h"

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

int main(int argc, char *argv[])
{
    application = new QApplication(argc, argv);
    // Fixes the per-user folders (settings, log, autosave) whatever the
    // executable is called by a package.
    QCoreApplication::setApplicationName("FVD");
#ifndef Q_OS_MAC
    const QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(dataDir);
    // A --grab run must not overwrite the log of an FVD++ that is open.
    const bool grabbing = QCoreApplication::arguments().contains("--grab");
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
    QString projectFile, grabFile, grabStyle, grabClearance, grabCamera;
    int grabShadows = -1, grabWidth = 1280, grabHeight = 720;
    const QStringList args = QCoreApplication::arguments();
    for(int i = 1; i < args.size(); ++i) {
        const QString& a = args[i];
        const bool hasValue = i+1 < args.size();
        if(a == "--grab" && hasValue) grabFile = args[++i];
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
    MainWindow::quietMode = !grabFile.isEmpty();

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
        QTimer::singleShot(1500, [grabFile]() {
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
