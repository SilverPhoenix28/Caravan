# Shortcuts for the local rAthena (docker-compose.yml in this folder).
#
#   make            list the targets
#   make up         build the image and start every server
#
# Each target is a thin wrapper over a `docker compose` command; `make -n
# <target>` prints it without running it. Works from any directory
# (make -C scripts/rathena up).
#
# Settings, on the command line (make logs SERVICE=web) or in the environment:
#   SERVICE    one service for logs / restart / shell (db, login, char, map, web)
#   COMPOSE    the compose command (default: docker compose)

.DEFAULT_GOAL := help

HERE    := $(dir $(abspath $(lastword $(MAKEFILE_LIST))))
COMPOSE ?= docker compose
DC      := $(COMPOSE) -f $(HERE)docker-compose.yml
SERVICE ?=
DB_LOGIN := -uragnarok -pragnarok ragnarok

.PHONY: help up build down stop restart ps logs shell sql web-sql reset

help:
	@echo "Local rAthena (login 127.0.0.1:6900, web server 127.0.0.1:8888):"
	@echo "  make up          build the image and start every server (db, login, char, map, web)"
	@echo "  make build       rebuild the rAthena image only"
	@echo "  make down        stop and remove the containers (the database volume stays)"
	@echo "  make stop        stop the containers, keep them"
	@echo "  make restart     restart every server, or one: SERVICE=web"
	@echo "  make ps          list the containers and their state"
	@echo "  make logs        follow the logs of every server, or one: SERVICE=map"
	@echo "  make shell       a shell in a server's container (SERVICE, default map)"
	@echo "  make sql         a MariaDB prompt on the ragnarok database"
	@echo "  make web-sql     create the web server's tables in an existing database"
	@echo "  make reset CONFIRM=yes   delete the containers and the database volume"

up:
	$(DC) up -d --build

build:
	$(DC) build

down:
	$(DC) down

stop:
	$(DC) stop

restart:
	$(DC) restart $(SERVICE)

ps:
	$(DC) ps

logs:
	$(DC) logs -f --tail=100 $(SERVICE)

shell:
	$(DC) exec $(or $(SERVICE),map) sh

sql:
	$(DC) exec db mariadb $(DB_LOGIN)

# MariaDB loads sql-files/ only into an empty database (first start), so a
# database created before the web server was added lacks its tables. web.sql
# only creates missing tables (CREATE TABLE IF NOT EXISTS), so this is safe to
# run again. The file comes from the rAthena image, the matching version.
web-sql:
	$(DC) run --rm --no-deps -T sql cat /rathena/sql-files/web.sql | $(DC) exec -T db mariadb $(DB_LOGIN)
	$(DC) restart web

# Deletes the accounts, characters and guilds: asks for CONFIRM=yes.
reset:
	@if [ "$(CONFIRM)" != "yes" ]; then echo "This deletes the database volume (accounts, characters). Run: make reset CONFIRM=yes"; exit 1; fi
	$(DC) down -v
