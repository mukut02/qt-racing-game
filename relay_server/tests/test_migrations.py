import sqlite3

import apex_relay_server as srv


def _versions(path):
    conn = sqlite3.connect(path)
    try:
        return [r[0] for r in conn.execute("SELECT version FROM schema_version ORDER BY version")]
    finally:
        conn.close()


def test_fresh_database_reaches_latest_version(temp_db):
    srv.get_db().close()
    assert _versions(temp_db) == list(range(1, len(srv.MIGRATIONS) + 1))


def test_legacy_database_without_version_table_is_upgraded_and_keeps_data(temp_db):
    # A database as the server created it before schema versioning existed.
    conn = sqlite3.connect(temp_db)
    srv._migration_1_base_schema(conn)
    conn.execute("INSERT INTO users (username, password_salt, password_hash, coins, created_at, last_login_at)"
                 " VALUES ('old', 's', 'h', 1234, 'x', 'x')")
    conn.commit()
    conn.close()

    c = srv.get_db()
    assert schema_row(c, "old")["coins"] == 1234
    c.close()
    assert _versions(temp_db)[-1] == len(srv.MIGRATIONS)


def schema_row(conn, name):
    return conn.execute("SELECT * FROM users WHERE username = ?", (name,)).fetchone()


def test_migrating_twice_does_not_duplicate_versions(temp_db):
    conn = srv.get_db()
    srv.migrate(conn)
    srv.migrate(conn)
    conn.close()
    assert _versions(temp_db) == list(range(1, len(srv.MIGRATIONS) + 1))


def test_failed_migration_rolls_back(temp_db, monkeypatch):
    def boom(conn):
        conn.execute("CREATE TABLE half_done (x INTEGER)")
        raise RuntimeError("fail")
    monkeypatch.setattr(srv, "MIGRATIONS", [srv._migration_1_base_schema, boom])
    conn = sqlite3.connect(temp_db)
    conn.row_factory = sqlite3.Row
    try:
        srv.migrate(conn)
    except RuntimeError:
        pass
    tables = {r[0] for r in conn.execute("SELECT name FROM sqlite_master WHERE type='table'")}
    assert "half_done" not in tables
    assert srv.schema_version(conn) == 1
    conn.close()
