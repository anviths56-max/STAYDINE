FROM gcc:12-bookworm

RUN apt-get update && apt-get install -y \
    libpq-dev \
    libssl-dev \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY . .
RUN rm -f staydine_server && make

EXPOSE 8080
CMD ["./staydine_server"]
