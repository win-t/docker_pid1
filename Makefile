all: docker_pid1_amd64 docker_pid1_aarch64

docker_pid1: main.c
	gcc -std=c23 \
	-Wall -Wextra -Wpedantic \
	-Wshadow -Wconversion -Wsign-conversion -Warith-conversion \
	-Wformat=2 -Wimplicit-fallthrough -Wundef -Wvla \
	-Wmissing-prototypes -Wwrite-strings -Wcast-qual \
	-Werror=format-security -Werror=implicit \
	-Werror=incompatible-pointer-types -Werror=int-conversion \
	-o docker_pid1 \
	$(EXTRA_CFLAGS) \
	main.c

docker_pid1_amd64: main.c Dockerfile.build
	docker build --platform linux/amd64 --pull -t docker_pid1_static_builder -f Dockerfile.build .
	docker run --rm docker_pid1_static_builder docker_pid1 | tar x
	docker rmi --no-prune docker_pid1_static_builder
	mv docker_pid1 docker_pid1_amd64
	rm -f docker_pid1

docker_pid1_aarch64: main.c Dockerfile.build
	docker build --platform linux/aarch64 --pull -t docker_pid1_static_builder -f Dockerfile.build .
	docker run --rm docker_pid1_static_builder docker_pid1 | tar x
	docker rmi --no-prune docker_pid1_static_builder
	mv docker_pid1 docker_pid1_aarch64
	rm -f docker_pid1

clean:
	rm -f docker_pid1 docker_pid1_amd64 docker_pid1_aarch64

.PHONY: all clean
