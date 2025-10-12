#ifndef __GST_TEST_FILTER_H__
#define __GST_TEST_FILTER_H__

#include <gst/base/gstbasetransform.h>

// C++からの利用時に名前修飾を防ぐために必須
G_BEGIN_DECLS

// GObjectの型システムに登録するためのマクロ
#define GST_TYPE_TEST_FILTER (gst_test_filter_get_type())
G_DECLARE_FINAL_TYPE(GstTestFilter, gst_test_filter, GST, TEST_FILTER, GstBaseTransform)

// エレメントのインスタンス構造体
struct _GstTestFilter {
    GstBaseTransform parent;
    
    // ここにエレメント固有のプロパティや変数を追加できます
};

// エレメントのクラス構造体 (GObjectのvtableのようなもの)
struct _GstTestFilterClass {
    GstBaseTransformClass parent_class;
};

G_END_DECLS

#endif /* __GST_TEST_FILTER_H__ */