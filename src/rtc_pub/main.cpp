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

    // Create GStreamer elements
    GstElement *source, *caps_nvmm, *nvconv, *videoconvert_capture, *caps_bgr, *appsink;
    GstElement *appsrc, *videoconvert, *encoder, *payloader, *udpsink_element;
    GMainLoop *loop;

    pipeline = gst_pipeline_new("aruco-pipeline");
    source = gst_element_factory_make("nvarguscamerasrc", "source");
    caps_nvmm = gst_element_factory_make("capsfilter", "caps_nvmm");
    nvconv = gst_element_factory_make("nvvidconv", "nvconv");
    encoder = gst_element_factory_make("x264enc", "encoder");
    payloader = gst_element_factory_make("rtph264pay", "payloader");
    udpsink_element = gst_element_factory_make("udpsink", "udpsink_element");
    loop = g_main_loop_new(NULL, FALSE);

    if (!pipeline || !source || !caps_nvmm || !nvconv || !encoder || !payloader || !udpsink_element) {
        std::cerr << "Not all elements could be created." << std::endl;
        return -1;
    }

    // Configure elements
    GstCaps *caps1 = gst_caps_from_string("video/x-raw(memory:NVMM), width=(int)640, height=(int)480, format=(string)NV12, framerate=(fraction)30/1");
    g_object_set(caps_nvmm, "caps", caps1, NULL);
    gst_caps_unref(caps1);

    g_object_set(nvconv, "flip-method", 0, NULL);

    g_object_set(G_OBJECT(encoder), "tune", 0x00000004 /* zerolatency */, "speed-preset", 1 /* ultrafast */, NULL);
    g_object_set(G_OBJECT(payloader), "config-interval", 1, "pt", 96, NULL);
    g_object_set(G_OBJECT(udpsink_element), "host", "192.168.11.11", "port", 5000, NULL);

    // Add all elements to the pipeline
    gst_bin_add_many(GST_BIN(pipeline), source, caps_nvmm, nvconv, encoder, payloader, udpsink_element, NULL);

    // Link the elements for the capture part of the pipeline
    if (gst_element_link_many(source, caps_nvmm, nvconv, encoder, payloader, udpsink_element, NULL) != TRUE) {
        std::cerr << "Elements for capture part could not be linked." << std::endl;
        gst_object_unref(pipeline);
        return -1;
    }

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