#ifndef _AUDIO_EXYNOS5_TEST_H
#define _AUDIO_EXYNOS5_TEST_H

#include <kunit/test.h>
#include "../abox.h"
#include "../abox_dma.h"
#include "../abox_qos.h"

struct abox_data *abox_get_abox_data(void);
struct device *abox_get_abox_dev(void);

#endif /* _AUDIO_EXYNOS5_TEST_H */
