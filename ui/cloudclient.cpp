/*
#    FVD++, an advanced coaster design tool for NoLimits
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

#include "cloudclient.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>

namespace
{
const char* Bucket = "projects";

QString dataDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
}

QString settingsPath()
{
    return dataDir() + "/cloud.ini";
}

QByteArray json(const QJsonObject& object)
{
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

// Calls done with the reply's body once it has finished.
void whenFinished(QNetworkReply* reply, std::function<void(QNetworkReply*, const QByteArray&)> done)
{
    QObject::connect(reply, &QNetworkReply::finished, reply, [reply, done]() {
        const QByteArray body = reply->readAll();
        done(reply, body);
        reply->deleteLater();
    });
}

bool succeeded(QNetworkReply* reply)
{
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    return reply->error() == QNetworkReply::NoError && status >= 200 && status < 300;
}
}

CloudClient* CloudClient::instance()
{
    static CloudClient* client = new CloudClient;
    return client;
}

CloudClient::CloudClient()
{
    QSettings s(settingsPath(), QSettings::IniFormat);
    url = s.value("server/url").toString();
    key = s.value("server/key").toString();
    refreshToken = s.value("session/refreshToken").toString();
    userId = s.value("session/userId").toString();
    userEmail = s.value("session/email").toString();
}

void CloudClient::saveSettings() const
{
    QSettings s(settingsPath(), QSettings::IniFormat);
    s.setValue("server/url", url);
    s.setValue("server/key", key);
    s.setValue("session/refreshToken", refreshToken);
    s.setValue("session/userId", userId);
    s.setValue("session/email", userEmail);
}

void CloudClient::setServer(const QString& serverUrl, const QString& apiKey)
{
    QString cleaned = serverUrl.trimmed();
    while(cleaned.endsWith('/')) cleaned.chop(1);
    if(cleaned != url || apiKey.trimmed() != key) clearSession();
    url = cleaned;
    key = apiKey.trimmed();
    saveSettings();
    emit sessionChanged();
}

QNetworkRequest CloudClient::request(const QString& path, bool authorized) const
{
    QNetworkRequest r(QUrl(url + path));
    r.setRawHeader("apikey", key.toUtf8());
    r.setRawHeader("Authorization", "Bearer " + (authorized ? accessToken : key).toUtf8());
    r.setTransferTimeout(30000);
    return r;
}

QString CloudClient::objectPath(const QString& name) const
{
    return QString("%1/%2/%3.fvd").arg(Bucket, userId, QString::fromUtf8(QUrl::toPercentEncoding(name)));
}

QString CloudClient::errorText(QNetworkReply* reply, const QByteArray& body)
{
    const QJsonObject o = QJsonDocument::fromJson(body).object();
    for(const char* field : { "error_description", "msg", "message", "error" }) {
        const QString text = o.value(field).toString();
        if(!text.isEmpty()) return text;
    }
    if(reply->error() != QNetworkReply::NoError) return reply->errorString();
    return tr("The server answered with status %1.")
        .arg(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt());
}

void CloudClient::takeSession(const QByteArray& body)
{
    const QJsonObject o = QJsonDocument::fromJson(body).object();
    accessToken = o.value("access_token").toString();
    refreshToken = o.value("refresh_token").toString();
    accessExpires = QDateTime::currentDateTimeUtc().addSecs(o.value("expires_in").toInt(3600));
    const QJsonObject user = o.value("user").toObject();
    if(!user.isEmpty()) {
        userId = user.value("id").toString();
        userEmail = user.value("email").toString();
    }
    saveSettings();
}

void CloudClient::clearSession()
{
    accessToken.clear();
    refreshToken.clear();
    userId.clear();
    userEmail.clear();
    accessExpires = QDateTime();
}

void CloudClient::signIn(const QString& email, const QString& password, Done done)
{
    if(!isConfigured()) { done(false, tr("No cloud server is set up.")); return; }
    QNetworkRequest r = request("/auth/v1/token?grant_type=password", false);
    r.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    QNetworkReply* reply = network.post(r, json({ { "email", email.trimmed() }, { "password", password } }));
    whenFinished(reply, [this, done](QNetworkReply* reply, const QByteArray& body) {
        if(!succeeded(reply)) { done(false, errorText(reply, body)); return; }
        takeSession(body);
        emit sessionChanged();
        done(true, QString());
    });
}

void CloudClient::signUp(const QString& email, const QString& password, Done done)
{
    if(!isConfigured()) { done(false, tr("No cloud server is set up.")); return; }
    QNetworkRequest r = request("/auth/v1/signup", false);
    r.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    QNetworkReply* reply = network.post(r, json({ { "email", email.trimmed() }, { "password", password } }));
    whenFinished(reply, [this, done](QNetworkReply* reply, const QByteArray& body) {
        if(!succeeded(reply)) { done(false, errorText(reply, body)); return; }
        if(QJsonDocument::fromJson(body).object().contains("access_token")) {
            takeSession(body);
            emit sessionChanged();
            done(true, QString());
        } else {
            done(true, tr("Account created. Confirm it with the link in the email we sent, then sign in."));
        }
    });
}

void CloudClient::signOut()
{
    if(!accessToken.isEmpty()) {
        QNetworkReply* reply = network.post(request("/auth/v1/logout", true), QByteArray());
        whenFinished(reply, [](QNetworkReply*, const QByteArray&) {});
    }
    clearSession();
    saveSettings();
    emit sessionChanged();
}

// Runs next with a valid access token, refreshing the session when needed.
void CloudClient::withSession(Done next)
{
    if(!isConfigured()) { next(false, tr("No cloud server is set up.")); return; }
    if(!isSignedIn()) { next(false, tr("Not signed in.")); return; }
    if(!accessToken.isEmpty() && QDateTime::currentDateTimeUtc().secsTo(accessExpires) > 60) {
        next(true, QString());
        return;
    }
    QNetworkRequest r = request("/auth/v1/token?grant_type=refresh_token", false);
    r.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    QNetworkReply* reply = network.post(r, json({ { "refresh_token", refreshToken } }));
    whenFinished(reply, [this, next](QNetworkReply* reply, const QByteArray& body) {
        if(succeeded(reply)) {
            takeSession(body);
            next(true, QString());
            return;
        }
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if(status >= 400 && status < 500) {     // session expired or revoked
            clearSession();
            saveSettings();
            emit sessionChanged();
            next(false, tr("Your session has ended. Please sign in again."));
        } else {
            next(false, errorText(reply, body));
        }
    });
}

void CloudClient::listProjects(Listed done)
{
    withSession([this, done](bool ok, const QString& error) {
        if(!ok) { done(false, error, {}); return; }
        QNetworkRequest r = request(QString("/storage/v1/object/list/%1").arg(Bucket), true);
        r.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        const QJsonObject query {
            { "prefix", userId + "/" },
            { "limit", 1000 },
            { "sortBy", QJsonObject { { "column", "updated_at" }, { "order", "desc" } } }
        };
        QNetworkReply* reply = network.post(r, json(query));
        whenFinished(reply, [done](QNetworkReply* reply, const QByteArray& body) {
            if(!succeeded(reply)) { done(false, errorText(reply, body), {}); return; }
            QList<Project> projects;
            for(const QJsonValue& value : QJsonDocument::fromJson(body).array()) {
                const QJsonObject o = value.toObject();
                const QString file = o.value("name").toString();
                if(!file.endsWith(".fvd", Qt::CaseInsensitive)) continue;
                Project p;
                p.name = file.left(file.size() - 4);
                p.modified = QDateTime::fromString(o.value("updated_at").toString(), Qt::ISODateWithMs).toLocalTime();
                p.size = o.value("metadata").toObject().value("size").toVariant().toLongLong();
                projects.append(p);
            }
            done(true, QString(), projects);
        });
    });
}

void CloudClient::upload(const QString& name, const QByteArray& data, Done done)
{
    withSession([this, name, data, done](bool ok, const QString& error) {
        if(!ok) { done(false, error); return; }
        QNetworkRequest r = request("/storage/v1/object/" + objectPath(name), true);
        r.setHeader(QNetworkRequest::ContentTypeHeader, "application/octet-stream");
        r.setRawHeader("x-upsert", "true");
        QNetworkReply* reply = network.post(r, data);
        whenFinished(reply, [done](QNetworkReply* reply, const QByteArray& body) {
            if(!succeeded(reply)) done(false, errorText(reply, body));
            else done(true, QString());
        });
    });
}

void CloudClient::download(const QString& name, Downloaded done)
{
    withSession([this, name, done](bool ok, const QString& error) {
        if(!ok) { done(false, error, {}); return; }
        QNetworkReply* reply = network.get(request("/storage/v1/object/authenticated/" + objectPath(name), true));
        whenFinished(reply, [done](QNetworkReply* reply, const QByteArray& body) {
            if(!succeeded(reply)) done(false, errorText(reply, body), {});
            else done(true, QString(), body);
        });
    });
}

void CloudClient::remove(const QString& name, Done done)
{
    withSession([this, name, done](bool ok, const QString& error) {
        if(!ok) { done(false, error); return; }
        QNetworkReply* reply = network.deleteResource(request("/storage/v1/object/" + objectPath(name), true));
        whenFinished(reply, [this, name, done](QNetworkReply* reply, const QByteArray& body) {
            if(!succeeded(reply)) { done(false, errorText(reply, body)); return; }
            QFile::remove(cachePath(name));
            done(true, QString());
        });
    });
}

QString CloudClient::cacheDir() const
{
    // Per user, so two accounts on one PC never mix their copies.
    const QString dir = dataDir() + "/cloud/" + (userId.isEmpty() ? QString("signed-out") : userId);
    QDir().mkpath(dir);
    return dir;
}

QString CloudClient::cachePath(const QString& name) const
{
    return cacheDir() + "/" + name + ".fvd";
}

QString CloudClient::projectNameFor(const QString& path) const
{
    if(path.isEmpty() || userId.isEmpty()) return QString();
    const QFileInfo file(path);
    if(file.suffix().compare("fvd", Qt::CaseInsensitive) != 0) return QString();
    if(QDir::cleanPath(file.absolutePath()).compare(QDir::cleanPath(cacheDir()), Qt::CaseInsensitive) != 0) {
        return QString();
    }
    return file.completeBaseName();
}

QString CloudClient::cleanName(const QString& name)
{
    QString cleaned = name.trimmed();
    if(cleaned.endsWith(".fvd", Qt::CaseInsensitive)) cleaned.chop(4);
    cleaned.replace(QRegularExpression("[^A-Za-z0-9 _.()-]"), "_");
    while(cleaned.startsWith('.')) cleaned.remove(0, 1);
    return cleaned.trimmed().left(100);
}
