FROM ubuntu:24.04 AS build
ARG MUDUO_REV=f1fc77e0c13b80e5086ff457362c8a86d1b609d4
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential cmake ca-certificates curl libboost-dev libmysqlcppconn-dev \
    nlohmann-json3-dev libcurl4-openssl-dev libssl-dev libargon2-dev \
    libhiredis-dev librabbitmq-dev libopencv-core-dev libopencv-dnn-dev \
    libopencv-imgproc-dev libopencv-imgcodecs-dev \
    && rm -rf /var/lib/apt/lists/*
RUN mkdir -p /build/muduo \
    && curl -fsSL --retry 3 --max-time 90 \
       "https://codeload.github.com/chenshuo/muduo/tar.gz/$MUDUO_REV" -o /tmp/muduo.tar.gz \
    && tar -xzf /tmp/muduo.tar.gz --strip-components=1 -C /build/muduo \
    && cmake -S /build/muduo -B /build/muduo/build \
       -DCMAKE_BUILD_TYPE=Release -DMUDUO_BUILD_EXAMPLES=OFF \
    && cmake --build /build/muduo/build --target muduo_net -j4
COPY scripts/fetch_onnxruntime.sh /build/fetch_onnxruntime.sh
RUN bash /build/fetch_onnxruntime.sh /build/onnxruntime
WORKDIR /build/app
COPY CMakeLists.txt ./
COPY include/ include/
COPY src/ src/
COPY web/ web/
COPY frontend/dist/ frontend/dist/
COPY sql/ sql/
RUN cmake -S . -B /build/study -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
       -DMUDUO_ROOT=/build/muduo -DONNXRUNTIME_ROOT=/build/onnxruntime \
    && cmake --build /build/study -j4 \
    && cmake --install /build/study --prefix /opt/http-study

FROM ubuntu:24.04 AS runtime
RUN apt-get update && apt-get install -y --no-install-recommends \
    ca-certificates curl libmysqlcppconn7t64 libcurl4t64 libssl3t64 libargon2-1 \
    libhiredis1.1.0 librabbitmq4 libopencv-core406t64 libopencv-dnn406t64 \
    libopencv-imgproc406t64 libopencv-imgcodecs406t64 libstdc++6 \
    && rm -rf /var/lib/apt/lists/* \
    && useradd --system --no-create-home --shell /usr/sbin/nologin study
COPY --from=build /opt/http-study/ /opt/http-study/
ENV HTTP_WEB_ROOT=/opt/http-study/share/http-study/web
USER study
WORKDIR /opt/http-study
ENTRYPOINT ["/opt/http-study/bin/tcp_server"]
