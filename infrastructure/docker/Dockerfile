# Construir desde la raíz del repo:
#   docker build -f infrastructure/docker/Dockerfile -t ppw-server .
FROM golang:1.24-alpine AS build
WORKDIR /src
COPY go.mod go.sum ./
RUN go mod download
COPY protocol ./protocol
COPY server ./server
RUN CGO_ENABLED=0 go build -trimpath -ldflags="-s -w" -o /out/ppw-server ./server/cmd/server

FROM gcr.io/distroless/static-debian12:nonroot
COPY --from=build /out/ppw-server /usr/local/bin/ppw-server
WORKDIR /data
VOLUME ["/data"]
EXPOSE 8080
USER nonroot:nonroot
ENTRYPOINT ["/usr/local/bin/ppw-server", "-addr", ":8080", "-db", "/data/catalog.sqlite"]
