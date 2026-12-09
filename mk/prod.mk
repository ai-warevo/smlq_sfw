# The production Compose scenario (`prod`): the release image, read-only rootfs, restart always — the bot as it
# runs. Reads PYTHON and the COMPOSE_* inputs from the root Makefile. The scenarios and their files: DOCKER,
# Compose services. The local ways and the WireMock double are mk/local.mk's.

PROD_COMPOSE = $(PYTHON) scripts/compose.py run --scenario=prod --brain=$(COMPOSE_LLM_BRAIN) \
               --embed=$(COMPOSE_LLM_EMBED) $(if $(filter 1,$(COMPOSE_LLM_OBS)),--obs)

.PHONY: prod prod-down prod-logs prod-shell prod-login prod-config prod-models

# The one way to run production: everything in Docker — the bot, the two chosen servers and (by default) the
# dashboards. The double is refused, so no stray variable reaches a production graph.
# make prod
# make prod COMPOSE_LLM_BRAIN=gpu COMPOSE_LLM_EMBED=gpu
# make prod COMPOSE_LLM_OBS=0
prod:
	$(PROD_COMPOSE) up -d

# make prod-down
prod-down:
	$(PROD_COMPOSE) --profiles-all down

# make prod-logs
# make prod-logs COMPOSE_SERVICE=llama-server-cpu
prod-logs:
	$(PROD_COMPOSE) --profiles-all logs -f --tail=200 "$(COMPOSE_SERVICE)"

# make prod-shell
prod-shell:
	$(PROD_COMPOSE) exec "$(COMPOSE_SERVICE)" bash

# The first login needs a TTY and the bot stopped, so two TDLib instances never share the session directory
# (DEPLOYMENT, First-time login): stop, run the image's entrypoint once interactively, start the service again.
# make prod-login
prod-login:
	$(PROD_COMPOSE) stop "$(COMPOSE_SERVICE)"
	$(PROD_COMPOSE) run --rm --no-deps -it "$(COMPOSE_SERVICE)"
	$(PROD_COMPOSE) up -d

# make prod-config COMPOSE_LLM_BRAIN=gpu
prod-config:
	$(PROD_COMPOSE) config

# The models volume is the same one under every scenario (one project name), so the local recipe is the one.
# make prod-models
prod-models:
	@$(MAKE) local-models
