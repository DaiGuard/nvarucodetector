#ifndef __GST_NV_TEST_FILTER_H__
#define __GST_NV_TEST_FILTER_H__

#include <gst/base/gstbasetransform.h>
#include <gst/video/video.h>

// C++からの利用時に名前修飾を防ぐために必須
G_BEGIN_DECLS

// GObjectの型システムに登録するためのマクロ
#define GST_TYPE_NV_TEST_FILTER (gst_nv_test_filter_get_type())
G_DECLARE_FINAL_TYPE(
    GstNvTestFilter,
    gst_nv_test_filter,
    GST, NV_TEST_FILTER,
    GstBaseTransform)

// エレメントのインスタンス構造体
struct _GstNvTestFilter {
    GstBaseTransform parent;
    GstVideoInfo video_info;
    // GstVideoInfo out_video_info; // ★★★ 不要なので削除 ★★★
};

// // エレメントのクラス構造体 (GObjectのvtableのようなもの)
// struct _GstNvTestFilterClass {
//     GstBaseTransformClass parent_class;
// };

G_END_DECLS

#endif  /* __GST_NV_TEST_FILTER_H__ */