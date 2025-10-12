#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "testfilter.h"

GST_DEBUG_CATEGORY_STATIC(gst_test_filter_debug);
#define GST_CAT_DEFAULT gst_test_filter_debug

G_DEFINE_TYPE(GstTestFilter, gst_test_filter, GST_TYPE_BASE_TRANSFORM)

static GstStaticPadTemplate sink_template = GST_STATIC_PAD_TEMPLATE(
    "sink",
    GST_PAD_SINK,
    GST_PAD_ALWAYS,
    GST_STATIC_CAPS_ANY);

static GstStaticPadTemplate src_template = GST_STATIC_PAD_TEMPLATE(
    "src",
    GST_PAD_SRC,
    GST_PAD_ALWAYS,
    GST_STATIC_CAPS_ANY);

static GstFlowReturn gst_test_filter_transform_ip(GstBaseTransform *base, GstBuffer *buf) {
    GstTestFilter *filter = GST_TEST_FILTER(base);
    g_print("Processing buffer of size: %zu\n", gst_buffer_get_size(buf));
    return GST_FLOW_OK;
}

static void gst_test_filter_class_init(GstTestFilterClass *klass) {
    GstElementClass *element_class = GST_ELEMENT_CLASS(klass);
    GstBaseTransformClass *basetransform_class = GST_BASE_TRANSFORM_CLASS(klass);

    gst_element_class_set_static_metadata(
        element_class,
        "Test Filter",
        "Filter/Effect/Video",
        "A simple test filter that processes video frames",
        "DaiGuard <zenith.or.w@gmail.com>"
    );

    gst_element_class_add_static_pad_template(
        element_class,
        &sink_template
    );
    gst_element_class_add_static_pad_template(
        element_class,
        &src_template
    );

    basetransform_class->transform_ip = GST_DEBUG_FUNCPTR(gst_test_filter_transform_ip);
}

static void gst_test_filter_init(GstTestFilter *filter) {
    // Initialization code here
}

gboolean plugin_init(GstPlugin *plugin) {
    GST_DEBUG_CATEGORY_INIT(gst_test_filter_debug, "testfilter", 0, "Test Filter");
    return gst_element_register(plugin, "testfilter", GST_RANK_NONE, GST_TYPE_TEST_FILTER);
}


#ifndef VERSION
#define VERSION "0.1"
#endif
#ifndef PACKAGE
#define PACKAGE "testfilter"
#endif
#ifndef PACKAGE_NAME
#define PACKAGE_NAME "Test Filter"
#endif
#ifndef PACKAGE_ORIGIN
#define PACKAGE_ORIGIN "https://example.com/"
#endif

GST_PLUGIN_DEFINE(
    GST_VERSION_MAJOR,
    GST_VERSION_MINOR,
    testfilter,
    "A simple test filter plugin",
    plugin_init,
    VERSION,
    "LGPL",
    PACKAGE_NAME,
    PACKAGE_ORIGIN
)