FROM python:3.12-slim

ENV PYTHONDONTWRITEBYTECODE=1 \
    PYTHONUNBUFFERED=1 \
    PORT=7779 \
    APEX_DB_PATH=/data/apex_accounts.db \
    APEX_BACKUP_DIR=/data/backups \
    APEX_WEB_ROOT=/app/web \
    APEX_DATA_DIR=/app/data

# Run as an unprivileged user. /data holds the database and backups, and is the only writable path.
RUN useradd -r -u 10001 -m apex \
    && mkdir -p /data/backups \
    && chown -R apex:apex /data

WORKDIR /app
COPY server/apex_relay_server.py /app/apex_relay_server.py
COPY web /app/web
COPY data /app/data

USER apex
EXPOSE 7779
VOLUME ["/data"]

HEALTHCHECK --interval=30s --timeout=5s --start-period=10s --retries=3 \
    CMD python -c "import os,urllib.request,sys; sys.exit(0 if urllib.request.urlopen('http://127.0.0.1:%s/health' % os.environ.get('PORT','7779'), timeout=4).status == 200 else 1)"

CMD ["python", "/app/apex_relay_server.py"]
