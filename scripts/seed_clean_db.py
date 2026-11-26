#!/usr/bin/env python3
"""Create a clean, privacy-safe coffeebreak.db seeded only with default admin credentials."""

import datetime
import hashlib
import os
import secrets
import sqlite3
import sys


def create_clean_db(db_path: str) -> None:
    if os.path.exists(db_path):
        os.remove(db_path)

    conn = sqlite3.connect(db_path)
    cur = conn.cursor()
    cur.execute("PRAGMA foreign_keys = ON;")

    cur.execute(
        "CREATE TABLE users ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT, "
        "username TEXT UNIQUE NOT NULL, "
        "password_hash TEXT NOT NULL, "
        "salt TEXT NOT NULL, "
        "role TEXT DEFAULT 'admin', "
        "is_active INTEGER DEFAULT 1, "
        "login_count INTEGER DEFAULT 0, "
        "last_login_at TEXT, "
        "created_at TEXT)"
    )
    cur.execute(
        "CREATE TABLE auth_audit_log ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT, "
        "username TEXT NOT NULL, "
        "event_type TEXT NOT NULL, "
        "role TEXT, "
        "host_name TEXT, "
        "details TEXT, "
        "timestamp TEXT NOT NULL)"
    )
    cur.execute(
        "CREATE TABLE app_sessions ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT, "
        "session_uuid TEXT UNIQUE NOT NULL, "
        "username TEXT NOT NULL, "
        "feed_mode TEXT, "
        "source_path TEXT, "
        "model_path TEXT, "
        "roi_rect TEXT, "
        "digit_mode TEXT, "
        "start_round INTEGER DEFAULT 0, "
        "highest_round INTEGER DEFAULT 0, "
        "rounds_completed INTEGER DEFAULT 0, "
        "avg_round_duration_sec REAL DEFAULT 0.0, "
        "fastest_round_sec REAL DEFAULT 0.0, "
        "slowest_round_sec REAL DEFAULT 0.0, "
        "started_at TEXT NOT NULL, "
        "ended_at TEXT)"
    )
    cur.execute(
        "CREATE TABLE roundsTable ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT, "
        "session_id INTEGER, "
        "username TEXT DEFAULT 'admin', "
        "round_number INTEGER NOT NULL, "
        "round_label TEXT, "
        "duration_sec REAL NOT NULL, "
        "duration_ms INTEGER DEFAULT 0, "
        "delta_prev_sec REAL DEFAULT 0.0, "
        "cumulative_run_sec REAL DEFAULT 0.0, "
        "ai_confidence REAL DEFAULT 0.0, "
        "digit_mode TEXT DEFAULT 'Auto', "
        "roi_x INTEGER DEFAULT 1684, "
        "roi_y INTEGER DEFAULT 29, "
        "roi_w INTEGER DEFAULT 189, "
        "roi_h INTEGER DEFAULT 130, "
        "feed_mode TEXT DEFAULT 'LiveCamera', "
        "source_name TEXT, "
        "video_pos_ms INTEGER DEFAULT 0, "
        "playback_speed REAL DEFAULT 1.0, "
        "gpu_temp_c REAL DEFAULT 0.0, "
        "gpu_util_pct REAL DEFAULT 0.0, "
        "vram_used_mb INTEGER DEFAULT 0, "
        "timestamp TEXT NOT NULL)"
    )
    cur.execute(
        "CREATE TABLE gpu_telemetry_log ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT, "
        "session_id INTEGER, "
        "gpu_name TEXT, "
        "temp_c REAL, "
        "fan_speed_pct REAL, "
        "gpu_util_pct REAL, "
        "mem_used_mb INTEGER, "
        "mem_total_mb INTEGER, "
        "current_round INTEGER DEFAULT 0, "
        "camera_fps INTEGER DEFAULT 0, "
        "internal_ip TEXT, "
        "external_ip TEXT, "
        "timestamp TEXT NOT NULL)"
    )
    cur.execute(
        "CREATE TABLE system_event_log ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT, "
        "session_id INTEGER, "
        "username TEXT, "
        "category TEXT, "
        "message TEXT NOT NULL, "
        "timestamp TEXT NOT NULL)"
    )
    cur.execute(
        "CREATE TABLE run_checkpoints ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT, "
        "session_id INTEGER, "
        "username TEXT DEFAULT 'admin', "
        "round_number INTEGER NOT NULL, "
        "essence INTEGER DEFAULT -1, "
        "lmg_ammo INTEGER DEFAULT -1, "
        "target_round INTEGER DEFAULT 1000, "
        "eta_sec REAL DEFAULT 0.0, "
        "gpu_temp_c REAL DEFAULT 0.0, "
        "note TEXT, "
        "timestamp TEXT NOT NULL)"
    )
    cur.execute(
        "CREATE TABLE dataTable ("
        "ID INTEGER PRIMARY KEY AUTOINCREMENT, "
        "x0 REAL, y0 REAL, z0 REAL, "
        "x1 REAL, y1 REAL, z1 REAL, "
        "x2 REAL, y2 REAL, z2 REAL, "
        "t INTEGER, date TEXT)"
    )

    cur.execute("CREATE INDEX idx_rounds_session ON roundsTable(session_id, round_number);")
    cur.execute("CREATE INDEX idx_gpu_session ON gpu_telemetry_log(session_id);")
    cur.execute("CREATE INDEX idx_events_session ON system_event_log(session_id);")
    cur.execute("CREATE INDEX idx_checkpoints_session ON run_checkpoints(session_id, round_number);")

    salt = secrets.token_hex(16)
    pw_hash = hashlib.sha256((salt + "admin").encode("utf-8")).hexdigest()
    now_iso = datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%d %H:%M:%S")
    cur.execute(
        "INSERT INTO users (username, password_hash, salt, role, is_active, login_count, created_at) "
        "VALUES ('admin', ?, ?, 'admin', 1, 0, ?)",
        (pw_hash, salt, now_iso),
    )

    conn.commit()
    conn.close()
    print(f"Seeded clean database: {db_path}")


if __name__ == "__main__":
    target = sys.argv[1] if len(sys.argv) > 1 else "coffeebreak.db"
    create_clean_db(target)
