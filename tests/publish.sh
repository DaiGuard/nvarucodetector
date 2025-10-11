#!/bin/sh
gst-launch-1.0 -v \
    nvarguscamerasrc sensor-id=0 ! \
    "video/x-raw(memory:NVMM), width=640, height=480, format=NV12, framerate=30/1" ! \
    nvvidconv flip-method=0 ! \
    x264enc tune=zerolatency speed-preset=ultrafast ! \
    rtph264pay config-interval=1 pt=96 ! \
    udpsink host=192.168.11.11 port=5000