FROM ubuntu:25.10 AS backend
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
    ca-certificates cmake g++ ninja-build \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /app
COPY . .
RUN cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build
RUN ./build/hft_tests

FROM node:24-bookworm AS frontend
WORKDIR /app/frontend
COPY frontend/package*.json ./
RUN npm install
COPY frontend ./
RUN npm run build

FROM ubuntu:25.10
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends ca-certificates nodejs \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /app
COPY --from=backend /app/build/hft_sim /app/hft_sim
COPY --from=backend /app/build/hft_bench /app/hft_bench
COPY --from=frontend /app/frontend/build /app/frontend/build
COPY --from=frontend /app/frontend/node_modules /app/frontend/node_modules
COPY --from=frontend /app/frontend/package.json /app/frontend/package.json
COPY data /app/data
COPY scripts /app/scripts
EXPOSE 9001 3000
ENV HOST=0.0.0.0
ENV PORT=3000
CMD ["/bin/sh", "-c", "./hft_sim data/synthetic/events.csv --serve & node frontend/build"]
