#!/usr/bin/env bash

# build and give the image a clear name
docker build -t libmaude-cvc5 .
# pull tarball out
docker create --name libmaude-tmp libmaude-cvc5
docker cp libmaude-tmp:/libmaude.tar.xz .
docker rm libmaude-tmp
# unpack
tar -xJf libmaude.tar.xz
ls -lh libmaude-pkg/

# you should see: libmaude.so  maude  config.h  include/  (and maybe libcvc5.a)