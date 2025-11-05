#include <iostream>
#include <vector>

#include <Argus/Argus.h>
#include <EGLStream/EGLStream.h>

#include <cuda.h>
#include <cudaEGL.h>
#include <npp.h>
#include <opencv2/opencv.hpp>
#include <opencv2/core/cuda.hpp>
#include <opencv2/cudaimgproc.hpp>

#include <cxxopts.hpp>


int main(int argc, char *argv[])
{
    cxxopts::Options options("egl_capture", "EGL Capture Example using Argus API");
    options.add_options()
        ("h,help", "Print help")   
        ("i,index", "Camera index", cxxopts::value<int>()->default_value("0"))
        ("s,sensormode", "Sensor mode index", cxxopts::value<int>()->default_value("0"))
        ;

    auto result = options.parse(argc, argv);
    int cameraIndex = result["index"].as<int>();
    int sensorMode = result["sensormode"].as<int>();

    if (result.count("help")) {
        std::cout << options.help() << std::endl;
        return 0;
    }

    Argus::Status status = Argus::STATUS_OK;

    // Initialize camera provider
    Argus::UniqueObj<Argus::CameraProvider> cameraProvider(Argus::CameraProvider::create());
    Argus::ICameraProvider *iCameraProvider = 
        Argus::interface_cast<Argus::ICameraProvider>(cameraProvider);
    if(iCameraProvider == nullptr) {
        std::cerr << "cannot get core camera provider interface" << std::endl;
        return -1;
    }
    else {
        std::cout << "Camera provider initialized" << std::endl;
    }

    // Get camera devices
    std::vector<Argus::CameraDevice*> cameraDevices;
    status = iCameraProvider->getCameraDevices(&cameraDevices);
    if(status != Argus::STATUS_OK) {
        std::cerr << "cannot get camera devices" << std::endl;
        return -1;
    }
    else {
        std::cout << "Number of camera devices: " << cameraDevices.size() << std::endl;
    }

    if(cameraDevices.size() == 0 || cameraIndex >= static_cast<int>(cameraDevices.size())) {
        std::cerr << "no camera devices" << std::endl;
        return -1;
    }

    // Get camera properties
    Argus::ICameraProperties *iCameraProperties = 
        Argus::interface_cast<Argus::ICameraProperties>(cameraDevices[cameraIndex]);
    if(iCameraProperties == nullptr) {
        std::cerr << "cannot get camera properties interface" << std::endl;
        return -1;
    }
    else {
        std::cout << "Camera properties interface obtained" << std::endl;
    }

    // Get sensor modes
    std::vector<Argus::SensorMode*> sensorModes;
    status = iCameraProperties->getAllSensorModes(&sensorModes);
    if(status != Argus::STATUS_OK) {
        std::cerr << "cannot get sensor modes" << std::endl;
        return -1;
    }
    else {
        std::cout << "Number of sensor modes: " << sensorModes.size() << std::endl;
    }

    if(sensorModes.size() == 0 || sensorMode >= static_cast<int>(sensorModes.size())) {
        std::cerr << "no sensor modes" << std::endl;
        return -1;
    }

    // Print sensor mode info
    std::cout << "Camera device ID: " << cameraIndex << std::endl;
    std::cout << "Sensor mode index: " << sensorMode << std::endl;
    Argus::ISensorMode *iSensorMode = 
        Argus::interface_cast<Argus::ISensorMode>(sensorModes[sensorMode]);
    if(iSensorMode == nullptr) {
        std::cerr << "cannot get sensor mode interface" << std::endl;
        return -1;
    }
    else {
        Argus::Size2D<uint32_t> resolution = iSensorMode->getResolution();
        printf("\tResolution:         %ux%u\n", resolution.width(), resolution.height());

        Argus::Range<float> hdrRatioRange = iSensorMode->getHdrRatioRange();
        printf("\tHdrRatioRange:  [%f, %f]\n",
            static_cast<float>(hdrRatioRange.min()),
            static_cast<float>(hdrRatioRange.max()));
    }

    // Create capture session
    Argus::UniqueObj<Argus::CaptureSession> captureSession(
        iCameraProvider->createCaptureSession(cameraDevices[cameraIndex], &status));
    if(status != Argus::STATUS_OK) {
        std::cerr << "cannot create capture session" << std::endl;
        return -1;
    }
    else {
        std::cout << "Capture session created" << std::endl;
    }

    // Create output stream
    Argus::ICaptureSession *iCaptureSession =
        Argus::interface_cast<Argus::ICaptureSession>(captureSession);
    if(iCaptureSession == nullptr) {
        std::cerr << "cannot get capture session interface" << std::endl;
        return -1;
    }
    else {
        std::cout << "Capture session interface obtained" << std::endl;
    }

    Argus::UniqueObj<Argus::OutputStreamSettings> streamSettings(
        iCaptureSession->createOutputStreamSettings(Argus::STREAM_TYPE_EGL));
    
    Argus::IEGLOutputStreamSettings *iEGLStreamSettings =
        Argus::interface_cast<Argus::IEGLOutputStreamSettings>(streamSettings);
    if(iEGLStreamSettings == nullptr) {
        std::cerr << "cannot get EGL stream settings interface" << std::endl;
        return -1;
    }

    iEGLStreamSettings->setPixelFormat(Argus::PIXEL_FMT_YCbCr_420_888);
    iEGLStreamSettings->setResolution(iSensorMode->getResolution());
    iEGLStreamSettings->setMetadataEnable(true);

    Argus::UniqueObj<Argus::OutputStream> outputStream(
        iCaptureSession->createOutputStream(streamSettings.get()));
    if(outputStream == NULL) {
        std::cerr << "cannot create output stream" << std::endl;
        return -1;
    }
    else {
        std::cout << "Output stream created" << std::endl;
    }

    // EGL setup
    EGLDisplay eglDisplay = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if(eglDisplay == EGL_NO_DISPLAY) {
        std::cerr << "cannot get EGL display" << std::endl;
        return -1;
    }
    else {
        std::cout << "EGL display obtained" << std::endl;
    }
    EGLBoolean eglStatus = eglInitialize(eglDisplay, NULL, NULL);
    if(eglStatus != EGL_TRUE) {
        std::cerr << "cannot initialize EGL" << std::endl;
        return -1;
    }
    else {
        std::cout << "EGL initialized" << std::endl;
    }

    // Driver APIの初期化処理を削除
    CUresult cuStatus = cuInit(0);
    CUdevice cuDevice;
    cuStatus = cuDeviceGet(&cuDevice, 0);
    CUcontext cuContext;
    cuStatus = cuCtxCreate(&cuContext, 0, cuDevice);

    // 型をRuntime APIのものに変更
    CUeglStreamConnection cuEGLStreamConnection;
    Argus::IEGLOutputStream *iEGLOutputStream =
        Argus::interface_cast<Argus::IEGLOutputStream>(outputStream);
    if(iEGLOutputStream == nullptr) {
        std::cerr << "cannot get EGL output stream interface" << std::endl;
        return -1;
    }
    else {
        std::cout << "EGL output stream interface obtained" << std::endl;
    }

    EGLStreamKHR eglStream = iEGLOutputStream->getEGLStream();
    // 関数をRuntime APIのものに変更
    cuStatus = cuEGLStreamConsumerConnect(&cuEGLStreamConnection, eglStream);
    if(cuStatus != CUDA_SUCCESS) {
        std::cerr << "cannot connect CUDA to EGL stream" << std::endl;
        return -1;
    }
    else {
        std::cout << "CUDA connected to EGL stream" << std::endl;
    }

    // Argus::UniqueObj<EGLStream::FrameConsumer> frameConsumer(
    //     EGLStream::FrameConsumer::create(outputStream.get()));
    // if(frameConsumer == NULL) {
    //     std::cerr << "cannot create frame consumer" << std::endl;
    //     return -1;
    // }
    // else {
    //     std::cout << "Frame consumer created" << std::endl;
    // }

    // EGLStream::IFrameConsumer *iFrameConsumer =
    //     Argus::interface_cast<EGLStream::IFrameConsumer>(frameConsumer);
    // if(iFrameConsumer == NULL) {
    //     std::cerr << "cannot get frame consumer interface" << std::endl;
    //     return -1;
    // }
    // else {
    //     std::cout << "Frame consumer interface obtained" << std::endl;
    // }

    // Argus::UniqueObj<Argus::Request> request(
    //     iCaptureSession->createRequest(Argus::CAPTURE_INTENT_STILL_CAPTURE));
    Argus::UniqueObj<Argus::Request> request(
        iCaptureSession->createRequest());
    Argus::IRequest *iRequest = Argus::interface_cast<Argus::IRequest>(request);
    if(iRequest == nullptr) {
        std::cerr << "cannot get request interface" << std::endl;
        return -1;
    }
    else {
        std::cout << "Request interface obtained" << std::endl;
    }

    status = iRequest->enableOutputStream(outputStream.get());
    if(status != Argus::STATUS_OK) {
        std::cerr << "cannot enable output stream on request" << std::endl;
        return -1;
    }
    else {
        std::cout << "Output stream enabled on request" << std::endl;
    }

    Argus::ISourceSettings *iSourceSettings =
        Argus::interface_cast<Argus::ISourceSettings>(request);
    if(iSourceSettings == nullptr) {
        std::cerr << "cannot get source settings interface" << std::endl;
        return -1;
    }
    else {
        std::cout << "Source settings interface obtained" << std::endl;
    }
    
    iSourceSettings->setSensorMode(sensorModes[sensorMode]);
    uint32_t requestId = iCaptureSession->capture(request.get());
    if(requestId == 0) {
        std::cerr << "cannot start capture request" << std::endl;
        return -1;
    }
    else {
        std::cout << "Capture request started with ID: " << requestId << std::endl;
    }

    iCaptureSession->repeat(request.get());
    std::cout << "Capture session set to repeat the request" << std::endl;

    while(true) {
        // 型をRuntime APIのものに変更
        CUeglFrame eglFrame;
        CUgraphicsResource cuResource;

        // 関数をRuntime APIのものに変更
        cuStatus = cuEGLStreamConsumerAcquireFrame(
            &cuEGLStreamConnection, &cuResource, NULL, 1000000000);
        if(cuStatus != CUDA_SUCCESS) {
            if(cuStatus == CUDA_ERROR_TIMEOUT) {
                continue;
            }
            else {
                std::cerr << "cannot acquire frame from EGL stream" << std::endl;
                break;
            }
        }

        // 関数をRuntime APIのものに変更
        cuStatus = cuGraphicsResourceGetMappedEglFrame(&eglFrame, cuResource, 0, 0);
        if(cuStatus != CUDA_SUCCESS) {
            std::cerr << "cannot get mapped EGL frame from CUDA resource" << std::endl;
            // 関数をRuntime APIのものに変更
            cuEGLStreamConsumerReleaseFrame(&cuEGLStreamConnection, cuResource, NULL);
            break;
        }

        size_t width = eglFrame.width;
        size_t height = eglFrame.height;
        std::cout << "Acquired frame: " << width << "x" << height << std::endl;

        cv::cuda::GpuMat gpu_mat_yuv(height + height / 2, width, CV_8UC1);
        cv::cuda::GpuMat gpu_mat_y(height, width, CV_8UC1);
        cv::cuda::GpuMat gpu_mat_uv(height / 2, width / 2, CV_8UC2);

        // EnumをRuntime APIのものに変更
        if(eglFrame.frameType == CU_EGL_FRAME_TYPE_PITCH) {
            void *devPtr = eglFrame.frame.pPitch[0];
            size_t pitch = eglFrame.pitch;

            std::cout << width << "x" << height << ", pitch=" << pitch << std::endl;

            cv::cuda::GpuMat temp_yuv(height + height / 2, width, CV_8UC1, devPtr, pitch);
            temp_yuv.copyTo(gpu_mat_yuv);
        }
        // EnumをRuntime APIのものに変更
        else if(eglFrame.frameType == CU_EGL_FRAME_TYPE_ARRAY) {
            // 型をRuntime APIのものに変更
            CUarray cudaYArray = eglFrame.frame.pArray[0];
            CUarray cudaUVArray = eglFrame.frame.pArray[1];

            std::cout << width << "x" << height << ", type=CUDA Array" << std::endl;

            // 1. Y平面のコピー
            CUDA_MEMCPY2D memcpy_params_y = { 0 };
            memcpy_params_y.srcMemoryType = CU_MEMORYTYPE_ARRAY;
            memcpy_params_y.srcArray = cudaYArray;
            memcpy_params_y.dstMemoryType = CU_MEMORYTYPE_DEVICE;
            // memcpy_params_y.dstDevice = (CUdeviceptr)gpu_mat_yuv.data;
            memcpy_params_y.dstDevice = (CUdeviceptr)gpu_mat_y.data;
            // memcpy_params_y.dstPitch = gpu_mat_yuv.step;
            memcpy_params_y.dstPitch = gpu_mat_y.step;
            memcpy_params_y.WidthInBytes = width;
            memcpy_params_y.Height = height; // Y平面の高さ

            cuStatus = cuMemcpy2D(&memcpy_params_y);
            if (cuStatus != CUDA_SUCCESS) {
                const char *errorStr = NULL;
                cuGetErrorString(cuStatus, &errorStr);
                std::cerr << "cuMemcpy2D failed for Y plane: " 
                          << (errorStr ? errorStr : "Unknown error") 
                          << " (" << cuStatus << ")" << std::endl;
                cuEGLStreamConsumerReleaseFrame(&cuEGLStreamConnection, cuResource, NULL);
                break;
            }

            // 2. UV平面のコピー
            CUDA_MEMCPY2D memcpy_params_uv = { 0 };
            memcpy_params_uv.srcMemoryType = CU_MEMORYTYPE_ARRAY;
            memcpy_params_uv.srcArray = cudaUVArray;
            memcpy_params_uv.dstMemoryType = CU_MEMORYTYPE_DEVICE;
            // memcpy_params_uv.dstDevice = (CUdeviceptr)gpu_mat_yuv.data + (gpu_mat_yuv.step * height);
            memcpy_params_uv.dstDevice = (CUdeviceptr)gpu_mat_uv.data;
            // memcpy_params_uv.dstPitch = gpu_mat_yuv.step;
            memcpy_params_uv.dstPitch = gpu_mat_uv.step;
            memcpy_params_uv.WidthInBytes = width; // UV平面の幅もYと同じ (UとVが交互に並んでいるため)
            memcpy_params_uv.Height = height / 2; // UV平面の高さ

            cuStatus = cuMemcpy2D(&memcpy_params_uv);
            if (cuStatus != CUDA_SUCCESS) {
                const char *errorStr = NULL;
                cuGetErrorString(cuStatus, &errorStr);
                std::cerr << "cuMemcpy2D failed for UV plane: " 
                          << (errorStr ? errorStr : "Unknown error") 
                          << " (" << cuStatus << ")" << std::endl;
                cuEGLStreamConsumerReleaseFrame(&cuEGLStreamConnection, cuResource, NULL);
                break;
            }

            NppiSize roi = {width, height};
            const Npp8u* src[2] = {gpu_mat_y.ptr<Npp8u>(), gpu_mat_uv.ptr<Npp8u>()};
            int srcStep = gpu_mat_y.step;
            
            cv::cuda::GpuMat gpu_mat_rgb(height, width, CV_8UC3);
            Npp8u* dst = gpu_mat_rgb.ptr<Npp8u>();
            int dstStep = gpu_mat_rgb.step;

            NppStatus nppStatus = nppiNV12ToBGR_8u_P2C3R(
                src, srcStep,
                dst, dstStep,
                roi);
            if (nppStatus != NPP_SUCCESS) {
                std::cerr << "NPP color conversion failed: " << nppStatus << std::endl;
                cuEGLStreamConsumerReleaseFrame(&cuEGLStreamConnection, cuResource, NULL);
                break;
            }

            cv::Mat mat_rgb;
            gpu_mat_rgb.download(mat_rgb);

            cv::imshow("EGL Capture", mat_rgb);
            if(cv::waitKey(1) == 27) { // ESCキーで終了
                std::cout << "ESC key pressed. Exiting..." << std::endl;
                // 関数をRuntime APIのものに変更
                cuEGLStreamConsumerReleaseFrame(&cuEGLStreamConnection, cuResource, NULL);
                break;
            }
        }
        else {
            std::cerr << "unsupported EGL frame type: " << eglFrame.frameType << std::endl;
            // 関数をRuntime APIのものに変更
            cuEGLStreamConsumerReleaseFrame(&cuEGLStreamConnection, cuResource, NULL);
            break;
        }    

        // 関数をRuntime APIのものに変更
        cuStatus = cuEGLStreamConsumerReleaseFrame(&cuEGLStreamConnection, cuResource, NULL);
        if(cuStatus != CUDA_SUCCESS ) {
            std::cerr << "cannot release frame to EGL stream" << std::endl;
            break;
        }
    }

    // Argus::UniqueObj<EGLStream::Frame> frame(
    //     iFrameConsumer->acquireFrame(5000000000, &status));
    // if(status != Argus::STATUS_OK) {
    //     std::cerr << "cannot acquire frame from EGL stream" << std::endl;
    //     return -1;
    // }
    // else {
    //     std::cout << "Frame acquired from EGL stream" << std::endl;
    // }

    // EGLStream::IFrame *iFrame =
    //     Argus::interface_cast<EGLStream::IFrame>(frame);
    // if(iFrame == NULL) {
    //     std::cerr << "cannot get frame interface" << std::endl;
    //     return -1;
    // }
    // else {
    //     std::cout << "Frame interface obtained" << std::endl;
    // }

    // EGLStream::Image *image = iFrame->getImage();
    // if(image == NULL) {
    //     std::cerr << "cannot get image from frame" << std::endl;
    //     return -1;
    // }
    // else {
    //     std::cout << "Image obtained from frame" << std::endl;
    // }

    // EGLStream::IImageJPEG *iImageJPEG =
    //     Argus::interface_cast<EGLStream::IImageJPEG>(image);
    // if(iImageJPEG == NULL) {
    //     std::cerr << "cannot get JPEG image interface" << std::endl;
    //     return -1;
    // }
    // else {
    //     std::cout << "JPEG image interface obtained" << std::endl;
    // }

    // status = iImageJPEG->writeJPEG("test.jpg");
    // if(status != Argus::STATUS_OK) {
    //     std::cerr << "cannot write JPEG image to file" << std::endl;
    //     return -1;
    // }
    // else {
    //     std::cout << "JPEG image written to test.jpg" << std::endl;
    // }   
 
    iCaptureSession->stopRepeat();
    iCaptureSession->waitForIdle();
    
    cuEGLStreamConsumerDisconnect(&cuEGLStreamConnection);
    cuCtxDestroy(cuContext);
    
    cameraProvider.reset();

    return 0;
}