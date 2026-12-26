FROM gcc:12-bookworm

RUN apt-get update && apt-get install -y \
    libsqlite3-dev \
    libssl-dev \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app

COPY . .

# The repository contains an old compiled binary. Always rebuild from current C source.
RUN rm -f staydine_server && make

EXPOSE 8080

CMD ["./staydine_server"]
