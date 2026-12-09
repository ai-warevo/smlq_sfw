# The production Compose scenario (`prod`): the release image, read-only rootfs, restart always — the bot as it
# runs. Reads PYTHON and the COMPOSE_* inputs from the root Makefile. The scenarios and their files: DOCKER,
# Compose services. The development container and the WireMock double are mk/local.mk's.

PROD_COMPOSE = $(PYTHON) scripts/compose.py run --scenario=prod --llm=$(COMPOSE_LLM) $(if $(COMPOSE_OBS),--obs)

.PHONY: prod-up prod-down prod-logs prod-shell prod-login prod-config prod-llm prod-models

# COMPOSE_LLM=integration is refused by scripts/compose.py, so a test double never reaches a production graph by a
# stray variable.
# make prod-up
# make prod-up COMPOSE_LLM=cpu
# make prod-up COMPOSE_LLM=gpu
# make prod-up COMPOSE_OBS=1 COMPOSE_LLM=cpu
prod-up:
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

# make prod-config COMPOSE_LLM=gpu
prod-config:
	$(PROD_COMPOSE) config

# The reply server and its embedding server; the bot mounts no loopback port from the prod scenario.
# make prod-llm
# make prod-llm COMPOSE_GPU=1
prod-llm:
	$(PROD_COMPOSE) up -d $(if $(COMPOSE_GPU),llama-server-gpu llama-embed-gpu,llama-server-cpu llama-embed-cpu)

# The models volume is the same one under either scenario, so the local target is the recipe.
# make prod-models
prod-models:
	@$(MAKE) local-docker-models
