#ifndef CLOUDCLIENT_H
#define CLOUDCLIENT_H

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

#include <QDateTime>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>

#include <functional>

class QNetworkReply;
class QNetworkRequest;

// Cloud projects: an account per user and their .fvd files, stored with a
// Supabase project (its Auth and Storage REST APIs, no SDK needed).
// packaging/cloud/README.md explains how to set the server up.
//
// Each user's projects live in the private storage bucket "projects" under
// "<user id>/<name>.fvd"; the bucket's policies only let a user reach their
// own folder. Opened cloud projects are kept as local copies in cacheDir(), so
// saving works as usual and is then uploaded.
class CloudClient : public QObject
{
    Q_OBJECT

public:
    struct Project
    {
        QString name;           // without ".fvd"
        QDateTime modified;
        qint64 size = 0;
    };

    using Done = std::function<void(bool ok, const QString& error)>;
    using Listed = std::function<void(bool ok, const QString& error, const QList<Project>& projects)>;
    using Downloaded = std::function<void(bool ok, const QString& error, const QByteArray& data)>;

    static CloudClient* instance();

    // Server: the Supabase project URL and its public (anon) API key.
    QString serverUrl() const { return url; }
    QString apiKey() const { return key; }
    void setServer(const QString& serverUrl, const QString& apiKey);
    bool isConfigured() const { return !url.isEmpty() && !key.isEmpty(); }

    bool isSignedIn() const { return !refreshToken.isEmpty(); }
    QString email() const { return userEmail; }

    void signIn(const QString& email, const QString& password, Done done);
    // ok with an error text: the account exists but must be confirmed by email first.
    void signUp(const QString& email, const QString& password, Done done);
    void signOut();

    void listProjects(Listed done);
    void upload(const QString& name, const QByteArray& data, Done done);
    void download(const QString& name, Downloaded done);
    void remove(const QString& name, Done done);

    // Local copies of cloud projects.
    QString cacheDir() const;
    QString cachePath(const QString& name) const;
    // The project name if path is the local copy of a cloud project, else empty.
    QString projectNameFor(const QString& path) const;
    // A name usable as a file name everywhere; empty if nothing usable is left.
    static QString cleanName(const QString& name);

signals:
    void sessionChanged();

private:
    CloudClient();

    QNetworkRequest request(const QString& path, bool authorized) const;
    QString objectPath(const QString& name) const;
    void withSession(Done next);
    void takeSession(const QByteArray& json);
    void clearSession();
    void saveSettings() const;
    static QString errorText(QNetworkReply* reply, const QByteArray& body);

    QNetworkAccessManager network;
    QString url, key;
    QString accessToken, refreshToken, userId, userEmail;
    QDateTime accessExpires;
};

#endif // CLOUDCLIENT_H
