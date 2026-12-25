/*
 * This file is part of MM-41
 *
 * MM-41 is free software: you can redistribute it and/or modify it under the
 * terms of the GNU General Public License as published by the Free Software
 * Foundation, either version 3 of the License, or (at your option) any later
 * version. See <https://www.gnu.org/licenses/>.
 */

/* nav: the useful core of the HP-41 Navigation Pac -- how far it is from
 * one place to another along the great circle, in which direction one sets
 * out, where one arrives, and the points on the way.
 *
 * A place is its latitude and longitude in decimal degrees, north and east
 * positive, as the sun words of the dates module take them. The location
 * words of the std module (alexandria, kranj, ...) leave a third item, the
 * name of the time zone; a zone name after a place is skipped here, so that
 *
 *     alexandria kranj gcdist
 *
 * works as written. Distances are in kilometres on a sphere of the Earth's
 * mean radius, which is what "great circle" means; against the ellipsoid
 * that is right to about half a percent. Bearings are in degrees clockwise
 * from north -- degrees, not radians, because latitude and longitude are.
 */

#include "module.h"
#include "errors.h"
#include "stack.h"

#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define TRY(e) do { if ((e) != 0) return -1; } while (0)

#define EARTH_RADIUS_KM 6371.0088          /* the IUGG mean radius */

static double rad(double d) { return d * (M_PI / 180.0); }
static double deg(double r) { return r * (180.0 / M_PI); }

/* A longitude brought into (-180, 180]. */
static double wrap_lon(double lon) {
  lon = fmod(lon, 360.0);
  if (lon > 180.0) lon -= 360.0;
  else if (lon <= -180.0) lon += 360.0;
  return lon;
}

/* The place on top of the stack, popped: lat lon, or lat lon "zone". */
static int pop_place(Stack *s, const char *what, const char *which, double *lat, double *lon) {
  if (s->top >= 0 && s->items[s->top].type == TYPE_STRING) {
    stack_element z = pop(s);
    stack_element_free(&z);
  }
  if (s->top < 1)
    return mm_error("%s: %s place needs a latitude and a longitude (in degrees; a zone name after them is skipped)", what, which);
  stack_coerce_real(s, 0); stack_coerce_real(s, 1);
  if (s->items[s->top].type != TYPE_REAL || s->items[s->top - 1].type != TYPE_REAL)
    return mm_error("%s: %s place needs a latitude and a longitude (in degrees; a zone name after them is skipped)", what, which);
  *lon = pop(s).real;
  *lat = pop(s).real;
  if (!isfinite(*lat) || *lat < -90.0 || *lat > 90.0)
    return mm_error("%s: the latitude of %s place must lie between -90 and 90 degrees (the latitude comes first)", what, which);
  if (!isfinite(*lon) || *lon < -360.0 || *lon > 360.0)
    return mm_error("%s: the longitude of %s place must lie between -180 and 180 degrees", what, which);
  return 0;
}

/* The angle between two places as seen from the centre of the Earth, by the
   haversine formula: it keeps its accuracy for places a few metres apart,
   where the law of cosines has none left. */
static double central_angle(double lat1, double lon1, double lat2, double lon2) {
  double p1 = rad(lat1), p2 = rad(lat2), dp = p2 - p1, dl = rad(lon2 - lon1);
  double sp = sin(0.5 * dp), sl = sin(0.5 * dl);
  double h = sp * sp + cos(p1) * cos(p2) * sl * sl;
  if (h > 1.0) h = 1.0;
  return 2.0 * atan2(sqrt(h), sqrt(1.0 - h));
}

/* place1 place2 -- km */
static int op_gcdist(Stack *s) {
  double lat1, lon1, lat2, lon2;
  TRY(pop_place(s, "gcdist", "the second", &lat2, &lon2));
  TRY(pop_place(s, "gcdist", "the first", &lat1, &lon1));
  push_real(s, EARTH_RADIUS_KM * central_angle(lat1, lon1, lat2, lon2));
  return 0;
}

/* place1 place2 -- degrees: the direction in which one sets out */
static int op_gcbearing(Stack *s) {
  double lat1, lon1, lat2, lon2;
  TRY(pop_place(s, "gcbearing", "the second", &lat2, &lon2));
  TRY(pop_place(s, "gcbearing", "the first", &lat1, &lon1));
  double p1 = rad(lat1), p2 = rad(lat2), dl = rad(lon2 - lon1);
  double y = sin(dl) * cos(p2), x = cos(p1) * sin(p2) - sin(p1) * cos(p2) * cos(dl);
  double b = (x == 0.0 && y == 0.0) ? 0.0 : deg(atan2(y, x));
  if (b < 0.0) b += 360.0;
  if (b >= 360.0) b = 0.0;
  push_real(s, b);
  return 0;
}

/* place bearing km -- lat lon: where one arrives */
static int op_gcdest(Stack *s) {
  double km, bearing, lat, lon;
  TRY(pop_two_reals(s, "gcdest", &bearing, &km));
  if (!isfinite(km)) return mm_error("gcdest: the distance is not a finite number");
  if (!isfinite(bearing)) return mm_error("gcdest: the bearing is not a finite number");
  TRY(pop_place(s, "gcdest", "the starting", &lat, &lon));
  double p1 = rad(lat), th = rad(bearing), d = km / EARTH_RADIUS_KM;
  double sp2 = sin(p1) * cos(d) + cos(p1) * sin(d) * cos(th);
  if (sp2 > 1.0) sp2 = 1.0;
  if (sp2 < -1.0) sp2 = -1.0;
  double p2 = asin(sp2);
  double l2 = rad(lon) + atan2(sin(th) * sin(d) * cos(p1), cos(d) - sin(p1) * sp2);
  push_real(s, deg(p2));
  push_real(s, wrap_lon(deg(l2)));
  return 0;
}

/* place1 place2 f -- lat lon: the point a fraction f of the way along */
static int op_gcpoint(Stack *s) {
  double f, lat1, lon1, lat2, lon2;
  TRY(pop_real_arg(s, "gcpoint", &f));
  if (!isfinite(f)) return mm_error("gcpoint: the fraction of the way is not a finite number");
  TRY(pop_place(s, "gcpoint", "the second", &lat2, &lon2));
  TRY(pop_place(s, "gcpoint", "the first", &lat1, &lon1));
  double d = central_angle(lat1, lon1, lat2, lon2);
  if (d == 0.0) { push_real(s, lat1); push_real(s, wrap_lon(lon1)); return 0; }
  if (sin(d) < 1e-9)
    return mm_error("gcpoint: the two places lie opposite each other on the globe, and every great circle joins them");
  double a = sin((1.0 - f) * d) / sin(d), b = sin(f * d) / sin(d);
  double p1 = rad(lat1), l1 = rad(lon1), p2 = rad(lat2), l2 = rad(lon2);
  double x = a * cos(p1) * cos(l1) + b * cos(p2) * cos(l2);
  double y = a * cos(p1) * sin(l1) + b * cos(p2) * sin(l2);
  double z = a * sin(p1) + b * sin(p2);
  push_real(s, deg(atan2(z, sqrt(x * x + y * y))));
  push_real(s, wrap_lon(deg(atan2(y, x))));
  return 0;
}

static const Op table[] = {
  { "gcdist", 4, op_gcdist, "Navigation", "lat1 lon1 lat2 lon2 -- km", "great-circle distance between two places, in kilometres (a zone name after a place is skipped: alexandria kranj gcdist)", "38.8 -77.05 46.24 14.36 gcdist" },
  { "gcbearing", 4, op_gcbearing, "Navigation", "lat1 lon1 lat2 lon2 -- bearing", "the direction in which the great circle leaves the first place for the second", "38.8 -77.05 46.24 14.36 gcbearing" },
  { "gcdest", 4, op_gcdest, "Navigation", "lat1 lon1 bearing km -- lat lon", "the place reached from the first by setting out on a bearing and keeping to the great circle for a distance", "38.8 -77.05 90 1000 gcdest" },
  { "gcpoint", 5, op_gcpoint, "Navigation", "lat1 lon1 lat2 lon2 frac -- lat lon", "the point a fraction of the way along the great circle from the first place to the second (0.5: half way)", "38.8 -77.05 46.24 14.36 0.5 gcpoint" },
};

const Module mm41_mod_nav = {
  "nav", "1.0", "great-circle distance, bearing, destination and waypoints between places given by latitude and longitude",
  table, (int)(sizeof table / sizeof table[0]), NULL, NULL, 0
};
