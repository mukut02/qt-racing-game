#ifndef PYTHONSERVER_H
#define PYTHONSERVER_H

#include <QElapsedTimer>
#include <QFileInfo>
#include <QProcess>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QtTest>

// Starts the real relay server (server/apex_relay_server.py) on a free port with a throw-away database, for tests that
// need the other end of the multiplayer protocol. start() returns false when python3 or the server is not available.
class PythonServer {
public:
    static quint16 freePort() {
        QTcpServer s;
        s.listen(QHostAddress::LocalHost, 0);
        return s.serverPort();
    }

    bool start() {
        const QString script = QStringLiteral(APEX_REPO_DIR "/server/apex_relay_server.py");
        if (!QFileInfo::exists(script)) return false;
        m_port = freePort();
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert("APEX_DB_PATH", m_dir.path() + "/accounts.db");
        env.insert("APEX_PBKDF2_ITERATIONS", "1000");
        env.insert("PORT", QString::number(m_port));
        env.insert("APEX_LOG_FILE", m_dir.path() + "/server.log");
        m_proc.setProcessEnvironment(env);
        m_proc.setProgram(QStringLiteral("python3"));
        m_proc.setArguments({script});
        m_proc.setProcessChannelMode(QProcess::MergedChannels);
        m_proc.start();
        if (!m_proc.waitForStarted(3000)) return false;
        // The server prints this only after it has bound the port. A trial connection is not proof: on CI macOS one
        // succeeded and the next real connection was refused.
        QElapsedTimer waited;
        waited.start();
        while (waited.elapsed() < 20000) {
            m_proc.waitForReadyRead(100);
            m_log += m_proc.readAll();
            if (m_log.contains("Listening on")) return true;
            if (m_proc.state() != QProcess::Running) break;
        }
        return false;
    }
    void stop() {
        m_proc.terminate();
        if (!m_proc.waitForFinished(3000)) m_proc.kill();
    }
    quint16 port() const { return m_port; }
    // What the server has printed so far, and whether it is still alive: for the message of a failing check.
    QByteArray report() {
        m_log += m_proc.readAll();
        return (m_proc.state() == QProcess::Running ? "server running\n" : "server NOT running\n") + m_log.right(3000);
    }
    QString endpoint() const { return QStringLiteral("127.0.0.1:%1").arg(m_port); }

private:
    QProcess m_proc;
    QTemporaryDir m_dir;
    quint16 m_port = 0;
    QByteArray m_log;
};

#endif // PYTHONSERVER_H
