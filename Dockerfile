FROM ubuntu:24.04 AS builder

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
    git curl wget ca-certificates \
    g++ gcc make m4 cmake ninja-build \
    autoconf automake libtool bison flex patch pkg-config \
    xz-utils zlib1g-dev \
    python3 python3-pip python3-tomli python3-pyparsing \
 && rm -rf /var/lib/apt/lists/*

ENV OPTLIB=/opt/maude-deps
ENV GMP_PATH=$OPTLIB
ENV CVC5_PATH=$OPTLIB

WORKDIR /build

# libsigsegv (static, PIC)
RUN curl -fLo libsigsegv-2.15.tar.gz \
        https://ftp.gnu.org/gnu/libsigsegv/libsigsegv-2.15.tar.gz \
 && tar xf libsigsegv-2.15.tar.gz \
 && cd libsigsegv-2.15 && mkdir Opt && cd Opt \
 && ../configure \
        CFLAGS="-g -fno-stack-protector -O3 -fPIC" \
        --prefix=$OPTLIB --enable-shared=no \
 && make -j$(nproc) && make install \
 && cd /build && rm -rf libsigsegv-2.15*

# GMP (static + cxx, PIC — no fat assembly)
RUN curl -fLo gmp-6.3.0.tar.xz \
        https://gmplib.org/download/gmp/gmp-6.3.0.tar.xz \
 && tar xf gmp-6.3.0.tar.xz \
 && cd gmp-6.3.0 && mkdir Opt && cd Opt \
 && ../configure \
        --prefix=$OPTLIB \
        --enable-cxx \
        --enable-shared=no \
        --with-pic \
        CFLAGS="-O2 -fPIC" \
        CXXFLAGS="-O2 -fPIC" \
 && make -j$(nproc) && make install \
 && cd /build && rm -rf gmp-6.3.0*

# MPFR (static, PIC)
RUN curl -fLo mpfr-4.2.1.tar.xz \
        https://ftp.gnu.org/gnu/mpfr/mpfr-4.2.1.tar.xz \
 && tar xf mpfr-4.2.1.tar.xz \
 && cd mpfr-4.2.1 && mkdir Opt && cd Opt \
 && ../configure \
        --prefix=$OPTLIB \
        --with-gmp=$OPTLIB \
        --enable-shared=no --disable-shared \
        CFLAGS="-O2 -fPIC" \
 && make -j$(nproc) && make install \
 && cd /build && rm -rf mpfr-4.2.1*

# BuDDy (static, PIC)
RUN curl -fLo buddy-2.4.tar.gz \
        https://github.com/utwente-fmt/buddy/releases/download/v2.4/buddy-2.4.tar.gz \
 && tar xf buddy-2.4.tar.gz \
 && cd buddy-2.4 && mkdir Opt && cd Opt \
 && ../configure \
        LDFLAGS=-lm \
        CFLAGS="-g -fno-stack-protector -O3 -fPIC" \
        CXXFLAGS="-g -fno-stack-protector -O3 -fPIC" \
        --prefix=$OPTLIB --disable-shared \
 && make -j$(nproc) && make install \
 && cd /build && rm -rf buddy-2.4*

# Tecla (static, PIC)
RUN curl -fLo libtecla-1.6.3.tar.gz \
        "https://sites.astro.caltech.edu/~mcs/tecla/libtecla-1.6.3.tar.gz" \
 && tar xf libtecla-1.6.3.tar.gz \
 && cd libtecla \
 && curl -fLo config.guess \
        "https://raw.githubusercontent.com/gcc-mirror/gcc/master/config.guess" \
 && curl -fLo config.sub \
        "https://raw.githubusercontent.com/gcc-mirror/gcc/master/config.sub" \
 && chmod +x config.guess config.sub \
 && ./configure \
        CFLAGS="-g -fno-stack-protector -O3 -fPIC" \
        --prefix=$OPTLIB \
 && make -j$(nproc) && make install \
 && cd /build && rm -rf libtecla*

# cvc5 (static)
RUN git clone --depth=1 https://github.com/cvc5/cvc5.git /build/cvc5

RUN cd /build/cvc5 \
 && ./configure.sh unrestricted \
        --prefix=$OPTLIB \
        --static \
        --static-binary \
        --auto-download \
        --poly \
        --no-pyvenv \
        --name=build \
        --dep-path=$OPTLIB \
 && cd build \
 && make -j$(nproc) && make install \
 && cd /build && rm -rf cvc5

# clone Maude at Mark's marvelous branch
RUN git clone --depth=1 \
        --branch feature/finite-set-theory-support-cvc5 \
        https://github.com/mindful-math/Maude.git \
        /build/Maude

# configure + build Maude (with -fPIC)
ENV MAUDE_BUILD_DIR=/build/Maude/Opt

RUN cd /build/Maude \
 && autoreconf -i \
 && mkdir -p Opt && cd Opt \
 && ../configure \
        --enable-shared \
        --enable-compiler \
        --with-smt=cvc5 \
        CXXFLAGS="-std=c++17 -O3 -Wall -fno-stack-protector -fPIC" \
        CPPFLAGS="-I$OPTLIB/include -I$OPTLIB/include/cvc5" \
        LDFLAGS="-L$OPTLIB/lib -static-libgcc -static-libstdc++" \
        LIBS="-lpicpoly -lpicpolyxx -lcadical -lmpfr $OPTLIB/lib/libgmpxx.a $OPTLIB/lib/libgmp.a" \
        GMP_LIBS="$OPTLIB/lib/libgmpxx.a $OPTLIB/lib/libgmp.a"

RUN cd $MAUDE_BUILD_DIR && make -j$(nproc)

# create PIC shared library....
RUN set -e \
 && cd $MAUDE_BUILD_DIR \
 && echo "==> Creating libmaude.so..." \
 && OBJS=$(find src -name '*.o' ! -name 'maude-main.o' | sort) \
 && g++ -shared -o libmaude.so \
      $OBJS \
      -L$OPTLIB/lib \
      -Wl,--whole-archive \
      -lcvc5 -lpicpoly -lpicpolyxx -lcadical \
      -Wl,--no-whole-archive \
      -lmpfr \
      $OPTLIB/lib/libgmpxx.a $OPTLIB/lib/libgmp.a \
      -lbdd -ltecla -lsigsegv \
      -static-libgcc -static-libstdc++ \
 && ls -lh libmaude.so \
 && echo "==> libmaude.so created"

# package dir + tarball
ENV PKG_DIR=/tmp/libmaude-pkg

RUN set -e \
 && echo "==> Packaging..." \
 && rm -rf "$PKG_DIR" && mkdir -p "$PKG_DIR" \
 && cp "$MAUDE_BUILD_DIR/config.h"    "$PKG_DIR/" \
 && cp "$MAUDE_BUILD_DIR/libmaude.so" "$PKG_DIR/" \
  && mkdir -p "$PKG_DIR/lib" \
  && cp -r "$OPTLIB/lib/" "$PKG_DIR/lib/" \

 && MAUDE_BIN=$(find /build/Maude -type f -name maude -executable | head -n1) \
 && [ -n "$MAUDE_BIN" ] || { echo "ERROR: maude binary not found"; exit 1; } \
 && cp -a "$MAUDE_BIN" "$PKG_DIR/" \
 && cp "$OPTLIB/lib/libcvc5.a" "$PKG_DIR/" 2>/dev/null || true \
 && mkdir -p "$PKG_DIR/include" \
 && find /build/Maude/src \( -name '*.hh' -o -name '*.h' \) \
      -exec cp --parents {} "$PKG_DIR/include/" \; 2>/dev/null || true \
 && echo "==> Creating tarball..." \
 && tar -C /tmp -cJf /tmp/libmaude.tar.xz libmaude-pkg \
 && ls -lh /tmp/libmaude.tar.xz \
 && echo "==> Package contents:" \
 && ls -lhR "$PKG_DIR/" \
 && echo "==> Done."

# export tar.xz
FROM ubuntu:24.04 AS export

COPY --from=builder /tmp/libmaude-pkg   /libmaude-pkg
COPY --from=builder /tmp/libmaude.tar.xz /libmaude.tar.xz

CMD ["ls", "-lh", "/libmaude-pkg", "/libmaude.tar.xz"]