/* w3d_sun.h - the one direction the sunlight comes from, shared by the converter (baked ground and far-shell light) and the
 * client (models, units, grass, shells made at run time). They have to agree: a building lit from one side on ground lit from
 * another is the first thing the eye notices.
 *
 * Render space: x = north, y = west, z = up. The original turns its light a little over the day: polar angle 127 degrees at
 * midnight and noon, 110 degrees at 6:00 and 18:00, always from the same quarter (azimuth 225 degrees), whatever the painted
 * sun does. Baked light can only have one direction: this is the noon / midnight one, at most 17 degrees off the original's. */
#ifndef W3D_SUN_H
#define W3D_SUN_H

#define W3D_SUN_X 0.5647f
#define W3D_SUN_Y 0.5647f
#define W3D_SUN_Z 0.6018f

/* How much of the sun a surface with this unit normal takes: max(0, N.L). Baked as a byte (0..255), never mixed with the
 * ambient light: the client adds the zone's two colours for the hour (light = ambient + sun * this). */
static inline float w3d_sun_amount(float nx, float ny, float nz) {
    const float d = nx * W3D_SUN_X + ny * W3D_SUN_Y + nz * W3D_SUN_Z;
    return d <= 0.0f ? 0.0f : d >= 1.0f ? 1.0f : d;
}
static inline unsigned char w3d_sun_byte(float nx, float ny, float nz) {
    return (unsigned char)(w3d_sun_amount(nx, ny, nz) * 255.0f + 0.5f);
}

#endif
