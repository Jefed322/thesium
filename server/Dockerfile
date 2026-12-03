FROM python:3.13-slim

WORKDIR /app

COPY requirements.txt .
RUN pip install --no-cache-dir -r requirements.txt

# 将源码放到 server/ 包内，使 `python -m server.app` 可直接运行
RUN mkdir -p /app/server /data
COPY . /app/server/

ENV PAPERSTUDIO_COLLAB_DATA=/data

EXPOSE 8787

VOLUME ["/data"]

CMD ["python", "-m", "server.app", "--host", "0.0.0.0", "--port", "8787"]
