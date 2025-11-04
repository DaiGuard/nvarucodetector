#include <iostream>
#include <vector>
#include <Argus/Argus.h>
#include <EGLStream/EGLStream.h>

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
    if(iCameraProvider == NULL) {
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
    if(iCameraProperties == NULL) {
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
    if(iSensorMode == NULL) {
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
    if(iCaptureSession == NULL) {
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
    if(iEGLStreamSettings == NULL) {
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

    Argus::UniqueObj<EGLStream::FrameConsumer> frameConsumer(
        EGLStream::FrameConsumer::create(outputStream.get()));
    if(frameConsumer == NULL) {
        std::cerr << "cannot create frame consumer" << std::endl;
        return -1;
    }
    else {
        std::cout << "Frame consumer created" << std::endl;
    }

    EGLStream::IFrameConsumer *iFrameConsumer =
        Argus::interface_cast<EGLStream::IFrameConsumer>(frameConsumer);
    if(iFrameConsumer == NULL) {
        std::cerr << "cannot get frame consumer interface" << std::endl;
        return -1;
    }
    else {
        std::cout << "Frame consumer interface obtained" << std::endl;
    }

    Argus::UniqueObj<Argus::Request> request(
        iCaptureSession->createRequest(Argus::CAPTURE_INTENT_STILL_CAPTURE));
    Argus::IRequest *iRequest = Argus::interface_cast<Argus::IRequest>(request);
    if(iRequest == NULL) {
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
    if(iSourceSettings == NULL) {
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

    Argus::UniqueObj<EGLStream::Frame> frame(
        iFrameConsumer->acquireFrame(5000000000, &status));
    if(status != Argus::STATUS_OK) {
        std::cerr << "cannot acquire frame from EGL stream" << std::endl;
        return -1;
    }
    else {
        std::cout << "Frame acquired from EGL stream" << std::endl;
    }

    EGLStream::IFrame *iFrame =
        Argus::interface_cast<EGLStream::IFrame>(frame);
    if(iFrame == NULL) {
        std::cerr << "cannot get frame interface" << std::endl;
        return -1;
    }
    else {
        std::cout << "Frame interface obtained" << std::endl;
    }

    EGLStream::Image *image = iFrame->getImage();
    if(image == NULL) {
        std::cerr << "cannot get image from frame" << std::endl;
        return -1;
    }
    else {
        std::cout << "Image obtained from frame" << std::endl;
    }

    EGLStream::IImageJPEG *iImageJPEG =
        Argus::interface_cast<EGLStream::IImageJPEG>(image);
    if(iImageJPEG == NULL) {
        std::cerr << "cannot get JPEG image interface" << std::endl;
        return -1;
    }
    else {
        std::cout << "JPEG image interface obtained" << std::endl;
    }

    status = iImageJPEG->writeJPEG("test.jpg");
    if(status != Argus::STATUS_OK) {
        std::cerr << "cannot write JPEG image to file" << std::endl;
        return -1;
    }
    else {
        std::cout << "JPEG image written to test.jpg" << std::endl;
    }   
    
    cameraProvider.reset();

    return 0;
}