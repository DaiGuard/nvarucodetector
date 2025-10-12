/*
 * main.cpp
 *
 * A simple GStreamer application to capture video from nvarguscamerasrc
 * and display it on the screen.
 *
 * To compile:
 * g++ main.cpp -o main $(pkg-config --cflags --libs gstreamer-1.0)
 *
 * To run:
 * ./main
 */

#include <iostream>
#include <gst/gst.h>
#include <gst/app/gstappsrc.h>
#include <opencv2/opencv.hpp>
#include <opencv2/aruco.hpp>
#include <opencv2/cudaobjdetect.hpp> 

// Data structure to hold application data
struct CustomData {
    GstElement *appsrc;
    cv::Ptr<cv::aruco::Dictionary> dictionary;
    cv::Ptr<cv::aruco::DetectorParameters> parameters;
    guint64 frame_count;
    GMainLoop *loop;
};

GstFlowReturn gst_app_src_push_buffer_with_timestamp(GstElement *appsrc, GstBuffer *buffer, guint64 timestamp) {
    GST_BUFFER_PTS(buffer) = timestamp;
    GST_BUFFER_DURATION(buffer) = gst_util_uint64_scale_int(1, GST_SECOND, 30); // Assuming 30 fps
    return gst_app_src_push_buffer(GST_APP_SRC(appsrc), buffer);
}

// Callback for new samples from appsink
static GstFlowReturn new_sample_callback(GstElement *sink, gpointer user_data) {
    GstSample *sample;
    auto *data = static_cast<CustomData*>(user_data);
    g_signal_emit_by_name(sink, "pull-sample", &sample);

    if (sample) {
        GstBuffer *buffer = gst_sample_get_buffer(sample);
        GstMapInfo map;
        if (gst_buffer_map(buffer, &map, GST_MAP_READ)) {
            GstCaps *caps = gst_sample_get_caps(sample);
            GstStructure *s = gst_caps_get_structure(caps, 0);
            int width, height;
            gst_structure_get_int(s, "width", &width);
            gst_structure_get_int(s, "height", &height);

            cv::Mat frame(height, width, CV_8UC3, (void*)map.data);
            std::vector<int> ids;
            std::vector<std::vector<cv::Point2f>> corners;
            cv::aruco::detectMarkers(frame, data->dictionary, corners, ids, data->parameters);

            if (!ids.empty()) {
                cv::aruco::drawDetectedMarkers(frame, corners, ids);
            }

            gsize size = frame.total() * frame.elemSize();
            GstBuffer *new_buffer = gst_buffer_new_allocate(NULL, size, NULL);
            gst_buffer_fill(new_buffer, 0, frame.data, size);

            gst_app_src_push_buffer_with_timestamp(data->appsrc, new_buffer, data->frame_count * gst_util_uint64_scale_int(1, GST_SECOND, 30));
            data->frame_count++;

            gst_buffer_unmap(buffer, &map);
        }
        gst_sample_unref(sample);
        return GST_FLOW_OK;
    }
    return GST_FLOW_ERROR;
}

// Callback for bus messages
static gboolean bus_callback(GstBus *bus, GstMessage *msg, gpointer data) {
    auto *loop = (GMainLoop *)data;
    switch (GST_MESSAGE_TYPE(msg)) {
        case GST_MESSAGE_EOS:
            g_print("End of stream\n");
            g_main_loop_quit(loop);
            break;
        case GST_MESSAGE_ERROR: {
            gchar *debug;
            GError *error;
            gst_message_parse_error(msg, &error, &debug);
            g_printerr("Error from element %s: %s\n", GST_OBJECT_NAME(msg->src), error->message);
            g_printerr("Debugging info: %s\n", debug ? debug : "none");
            g_error_free(error);
            g_free(debug);
            g_main_loop_quit(loop);
            break;
        }
        default:
            break;
    }
    return TRUE;
}


int main(int argc, char *argv[]) {
    // Initialize GStreamer
    gst_init(&argc, &argv);

    GstElement *pipeline;
    GstBus *bus;
    GstMessage *msg;
    GError *err = NULL;

    // Initialize aruco dictionary and parameters
    // detectMarkers requires a Ptr, so we create one from the object returned by getPredefinedDictionary.
    cv::Ptr<cv::aruco::Dictionary> dictionary = cv::makePtr<cv::aruco::Dictionary>(cv::aruco::getPredefinedDictionary(cv::aruco::DICT_4X4_50));
    cv::Ptr<cv::aruco::DetectorParameters> parameters = cv::makePtr<cv::aruco::DetectorParameters>();

    // Data structure to hold application data
    CustomData data;
    data.dictionary = dictionary;
    data.parameters = parameters;
    data.frame_count = 0;

    // Create GStreamer elements
    GstElement *source, *caps_nvmm, *nvconv, *caps_bgr, *appsink;
    GstElement *appsrc, *videoconvert, *encoder, *payloader, *udpsink_element;
    GMainLoop *loop;

    pipeline = gst_pipeline_new("aruco-pipeline");
    source = gst_element_factory_make("nvarguscamerasrc", "source");
    caps_nvmm = gst_element_factory_make("capsfilter", "caps_nvmm");
    nvconv = gst_element_factory_make("nvvidconv", "nvconv");
    caps_bgr = gst_element_factory_make("capsfilter", "caps_bgr");
    appsink = gst_element_factory_make("appsink", "sink");
    appsrc = gst_element_factory_make("appsrc", "src");
    videoconvert = gst_element_factory_make("videoconvert", "vconv");
    encoder = gst_element_factory_make("x264enc", "encoder");
    payloader = gst_element_factory_make("rtph264pay", "payloader");
    udpsink_element = gst_element_factory_make("udpsink", "udpsink_element");
    loop = g_main_loop_new(NULL, FALSE);

    data.loop = loop;
    data.appsrc = appsrc;

    if (!pipeline || !source || !caps_nvmm || !nvconv || !caps_bgr || !appsink || !appsrc || !videoconvert || !encoder || !payloader || !udpsink_element) {
        std::cerr << "Not all elements could be created." << std::endl;
        return -1;
    }

    // Configure elements
    GstCaps *caps1 = gst_caps_from_string("video/x-raw(memory:NVMM), width=(int)640, height=(int)480, format=(string)NV12, framerate=(fraction)30/1");
    g_object_set(caps_nvmm, "caps", caps1, NULL);
    gst_caps_unref(caps1);

    g_object_set(nvconv, "flip-method", 0, NULL);

    GstCaps *caps2 = gst_caps_from_string("video/x-raw, format=(string)BGR, width=(int)640, height=(int)480");
    g_object_set(caps_bgr, "caps", caps2, NULL);
    g_object_set(G_OBJECT(appsink), "caps", caps2, "emit-signals", TRUE, NULL);
    gst_caps_unref(caps2);

    GstCaps *caps3 = gst_caps_from_string("video/x-raw, format=BGR, width=640, height=480, framerate=30/1");
    g_object_set(G_OBJECT(appsrc), "caps", caps3, "format", GST_FORMAT_TIME, NULL);
    gst_caps_unref(caps3);

    g_object_set(G_OBJECT(encoder), "tune", 0x00000004 /* zerolatency */, "speed-preset", 1 /* ultrafast */, NULL);
    g_object_set(G_OBJECT(payloader), "config-interval", 1, "pt", 96, NULL);
    g_object_set(G_OBJECT(udpsink_element), "host", "192.168.11.11", "port", 5000, NULL);

    // Add all elements to the pipeline
    gst_bin_add_many(GST_BIN(pipeline), source, caps_nvmm, nvconv, caps_bgr, appsink, appsrc, videoconvert, encoder, payloader, udpsink_element, NULL);

    // Link the elements for the capture part of the pipeline
    if (gst_element_link_many(source, caps_nvmm, nvconv, caps_bgr, appsink, NULL) != TRUE) {
        std::cerr << "Elements for capture part could not be linked." << std::endl;
        gst_object_unref(pipeline);
        return -1;
    }

    // Link the elements for the streaming part of the pipeline
    if (gst_element_link_many(appsrc, videoconvert, encoder, payloader, udpsink_element, NULL) != TRUE) {
        std::cerr << "Elements for streaming part could not be linked." << std::endl;
        gst_object_unref(pipeline);
        return -1;
    }

    // Callback for new samples from appsink
    g_signal_connect(appsink, "new-sample", G_CALLBACK(new_sample_callback), &data);

    // Callback for bus messages
    bus = gst_element_get_bus(pipeline);
    gst_bus_add_watch(bus, bus_callback, loop);
    gst_object_unref(bus);

    // Start playing the pipeline
    if (gst_element_set_state(pipeline, GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE) {
        std::cerr << "Unable to set the pipeline to the playing state." << std::endl;
        gst_object_unref(pipeline);
        return -1;
    }

    std::cout << "Running..." << std::endl;
    g_main_loop_run(loop);

    // Free resources
    std::cout << "Stopping pipeline..." << std::endl;
    gst_element_set_state(pipeline, GST_STATE_NULL);
    gst_object_unref(pipeline);
    g_main_loop_unref(loop);
    std::cout << "Pipeline stopped." << std::endl;

    return 0;
}