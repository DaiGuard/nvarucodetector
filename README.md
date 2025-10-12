# nvarucodetector

This is a deepstream element to find aruco markers.

---

## Algorithm


## Usages

### build

```bash
mkdir build
cd build 
cmake ..
make
```

### rtc_pub

```bash
cd build
./rtc_pub
```

### testfilter

```bash
cd build
export GST_PLUGIN_PATH=$(pwd)
# エレメント内容の確認
gst-inspec-1.0 testfilter
# テスト動作
gst-launch-1.0 \
    nvarguscamerasrc ! \
    "video/x-raw(memory:NVMM),width=640,height=480,framerate=30/1" ! \
    nvvidconv ! \
    testfilter ! \
    autovideosink
```
