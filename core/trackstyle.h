#ifndef TRACKSTYLE_H
#define TRACKSTYLE_H

/*
#    FVD++, an advanced coaster design tool for NoLimits
#    Copyright (C) 2012-2015, Stephan "Lenny" Alt <alt.stephan@web.de>
#
#    Custom track style format (.fvdtrack + .glb) and the community styles
#    come from openFVeiD, Copyright (C) 2026 Veia <h27ck@proton.me>,
#    https://github.com/H27CK/openFVeiD
#
#    This program is free software: you can redistribute it and/or modify
#    it under the terms of the GNU General Public License as published by
#    the Free Software Foundation, either version 3 of the License, or
#    (at your option) any later version.
#
#    This program is distributed in the hope that it will be useful,
#    but WITHOUT ANY WARRANTY; without even the implied warranty of
#    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
#    GNU General Public License for more details.
#
#    You should have received a copy of the GNU General Public License
#    along with this program. If not, see <http://www.gnu.org/licenses/>.
*/

#include <QString>
#include <QList>
#include <QVector>
#include <glm/glm.hpp>

// One vertex of a style mesh. Z runs along the track; X is lateral and Y is
// normal to the track, both in meters relative to the track center.
struct StyleVertex
{
    glm::vec3 pos;
    glm::vec3 normal;
    glm::vec2 uv;
    float faceRefZ;     // Z of the triangle center, for flat shading along the track
};
static_assert(sizeof(StyleVertex) == 36, "StyleVertex is uploaded as a vertex buffer");

// A triangle mesh that gets bent along the track: a .glb asset or an extrusion primitive.
class StyleModel
{
public:
    bool load(const QString &path);     // first mesh/primitive of a binary glTF (.glb)

    QVector<StyleVertex> vertices;      // unindexed triangle list
    QVector<quint32> indices;           // only used while building
    float minZ = 0.f;
    bool valid = false;
};

// A parsed .fvdtrack file: rails/spines as extrusions plus repeated .glb assets.
class TrackStyle
{
public:
    enum Shape { Cylinder = 0, Box = 1 };

    struct Extrusion
    {
        int shape = Cylinder;
        glm::vec2 size = glm::vec2(0.5f);   // diameter (cylinder) or width/height (box)
        glm::vec2 offset = glm::vec2(0.f);  // lateral / normal offset from the track center
    };

    struct Asset
    {
        QString file;               // full path of the .glb
        float startDist = 0.f;      // meters along the track
        float endDist = -1.f;       // < 0: to the end of the track
        float interval = 1.f;       // spacing between copies
        glm::vec3 color = glm::vec3(0.6f);
        bool smoothAlongSpline = true;
    };

    // Summary used for menus, without loading any meshes.
    struct Info
    {
        QString path;
        QString manufacturer;
        QString type;
        QString author;
        bool clearance = false;
        QString displayName() const;
    };

    bool load(const QString &path);

    QString path;
    Info info;
    QVector<Extrusion> extrusions;
    QVector<Asset> assets;

    // All styles bundled in the resources (:/track_styles) and in the
    // "track_styles" folder next to the executable, sorted for display.
    static QList<Info> available();

    // Loaded meshes are cached for the lifetime of the application.
    static const StyleModel *model(const QString &path);
    static const StyleModel *primitive(int shape, int meshQuality);
};

// Heartline heights and gauges of common coaster types, from openFVeiD's
// docs/coaster_specs.md.
struct CoasterPreset
{
    const char *name;
    float heartline;    // meters
    float gauge;        // meters
};
extern const CoasterPreset coasterPresets[];
extern const int coasterPresetCount;

#endif // TRACKSTYLE_H
