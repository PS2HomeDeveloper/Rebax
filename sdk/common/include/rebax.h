/*
 * Rebax Engine public native API.
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
#ifndef REBAX_H
#define REBAX_H
#ifdef __cplusplus
extern "C" {
#endif

typedef struct rebax_image_t rebax_image_t;

int rebax_init(void);
int rebax_begin_frame(void);
void rebax_end_frame(void);
void rebax_shutdown(void);
void rebax_quit(void);

void rebax_camera2d_set(float x, float y, float zoom);
void rebax_camera2d_get(float *x, float *y, float *zoom);
void rebax_camera2d_reset(void);
void rebax_camera3d_set(const float position[3], const float rotation[3], float field_of_view, float near_plane, float far_plane);
void rebax_camera3d_get(float position[3], float rotation[3], float *field_of_view, float *near_plane, float *far_plane);
void rebax_camera3d_reset(void);

void rebax_log(const char *message);
float rebax_delta_time(void);
int rebax_key_down(int key);
int rebax_key_pressed(int key);

rebax_image_t *rebax_image_load(const char *asset_path);
void rebax_image_free(rebax_image_t *image);
int rebax_image_draw(rebax_image_t *image, float x, float y, float width, float height);

#ifdef __cplusplus
}
#endif
#endif
