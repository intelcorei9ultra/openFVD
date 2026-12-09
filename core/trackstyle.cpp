/*
#    FVD++, an advanced coaster design tool for NoLimits
#    Copyright (C) 2012-2015, Stephan "Lenny" Alt <alt.stephan@web.de>
#
#    Custom track style format (.fvdtrack + .glb), mesh loading and the
#    extrusion primitives follow openFVeiD, Copyright (C) 2026 Veia
#    <h27ck@proton.me>, https://github.com/H27CK/openFVeiD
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

#define CGLTF_IMPLEMENTATION
#include "cgltf.h"

#include "trackstyle.h"

#include <QCoreApplication>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QTextStream>
#include <QtDebug>
#include <algorithm>
#include <cmath>
#include <memory>

namespace
{
// Text between the first and last double quote, or the first word.
QString quotedValue(const QString &rest)
{
    const int q1 = rest.indexOf('"');
    const int q2 = rest.lastIndexOf('"');
    if(q1 >= 0 && q2 > q1) return rest.mid(q1 + 1, q2 - q1 - 1);
    return rest.trimmed().section(' ', 0, 0);
}

void computeFaceRefZ(StyleModel &m)
{
    for(int t = 0; t + 2 < m.indices.size(); t += 3)
    {
        StyleVertex &a = m.vertices[m.indices[t]];
        StyleVertex &b = m.vertices[m.indices[t + 1]];
        StyleVertex &c = m.vertices[m.indices[t + 2]];
        const float z = (a.pos.z + b.pos.z + c.pos.z) / 3.f;
        a.faceRefZ = b.faceRefZ = c.faceRefZ = z;
    }
}
}

/* ---------------------------------------------------------------------------
 *  StyleModel
 * ------------------------------------------------------------------------ */

bool StyleModel::load(const QString &path)
{
    vertices.clear();
    indices.clear();
    valid = false;

    QFile file(path);
    if(!file.open(QIODevice::ReadOnly))
    {
        qWarning("Track style: cannot open %s", qPrintable(path));
        return false;
    }
    const QByteArray bytes = file.readAll();

    cgltf_options options = {};
    cgltf_data *data = nullptr;
    if(cgltf_parse(&options, bytes.constData(), cgltf_size(bytes.size()), &data) != cgltf_result_success)
    {
        qWarning("Track style: %s is not a valid glTF file", qPrintable(path));
        return false;
    }
    // Binary glTF keeps its buffer in the file itself, so no base path is needed.
    if(cgltf_load_buffers(&options, data, nullptr) != cgltf_result_success
       || data->meshes_count == 0 || data->meshes[0].primitives_count == 0)
    {
        qWarning("Track style: %s has no usable mesh", qPrintable(path));
        cgltf_free(data);
        return false;
    }

    const cgltf_primitive *primitive = &data->meshes[0].primitives[0];
    const cgltf_accessor *posAccessor = nullptr;
    const cgltf_accessor *normAccessor = nullptr;
    const cgltf_accessor *uvAccessor = nullptr;
    for(cgltf_size i = 0; i < primitive->attributes_count; ++i)
    {
        const cgltf_attribute &attr = primitive->attributes[i];
        if(attr.type == cgltf_attribute_type_position) posAccessor = attr.data;
        else if(attr.type == cgltf_attribute_type_normal) normAccessor = attr.data;
        else if(attr.type == cgltf_attribute_type_texcoord && !uvAccessor) uvAccessor = attr.data;
    }
    if(!posAccessor)
    {
        cgltf_free(data);
        return false;
    }

    QVector<StyleVertex> source(int(posAccessor->count));
    for(int i = 0; i < source.size(); ++i)
    {
        StyleVertex &v = source[i];
        float p[3] = { 0.f, 0.f, 0.f };
        cgltf_accessor_read_float(posAccessor, cgltf_size(i), p, 3);
        v.pos = glm::vec3(p[0], p[1], p[2]);
        float n[3] = { 0.f, 1.f, 0.f };
        if(normAccessor) cgltf_accessor_read_float(normAccessor, cgltf_size(i), n, 3);
        v.normal = glm::vec3(n[0], n[1], n[2]);
        float t[2] = { 0.f, 0.f };
        if(uvAccessor) cgltf_accessor_read_float(uvAccessor, cgltf_size(i), t, 2);
        v.uv = glm::vec2(t[0], t[1]);
        v.faceRefZ = 0.f;
    }

    QVector<quint32> sourceIndices;
    if(primitive->indices)
    {
        sourceIndices.resize(int(primitive->indices->count));
        for(int i = 0; i < sourceIndices.size(); ++i)
        {
            sourceIndices[i] = quint32(cgltf_accessor_read_index(primitive->indices, cgltf_size(i)));
        }
    }
    else
    {
        sourceIndices.resize(source.size());
        for(int i = 0; i < source.size(); ++i) sourceIndices[i] = quint32(i);
    }
    cgltf_free(data);

    // Unindex the triangles so each corner can carry its face's reference Z
    // (and a face normal when the file has none).
    vertices.reserve(sourceIndices.size());
    indices.reserve(sourceIndices.size());
    for(int t = 0; t + 2 < sourceIndices.size(); t += 3)
    {
        const quint32 i0 = sourceIndices[t], i1 = sourceIndices[t + 1], i2 = sourceIndices[t + 2];
        if(i0 >= quint32(source.size()) || i1 >= quint32(source.size()) || i2 >= quint32(source.size())) continue;
        glm::vec3 faceNormal = glm::cross(source[i1].pos - source[i0].pos, source[i2].pos - source[i0].pos);
        faceNormal = glm::dot(faceNormal, faceNormal) > 0.f ? glm::normalize(faceNormal) : glm::vec3(0.f, 1.f, 0.f);
        for(quint32 corner : { i0, i1, i2 })
        {
            StyleVertex v = source[corner];
            if(!normAccessor) v.normal = faceNormal;
            indices.append(quint32(vertices.size()));
            vertices.append(v);
        }
    }
    computeFaceRefZ(*this);
    indices.clear();

    if(vertices.isEmpty()) return false;
    minZ = vertices[0].pos.z;
    for(const StyleVertex &v : vertices) minZ = std::min(minZ, v.pos.z);
    valid = true;
    return true;
}

/* ---------------------------------------------------------------------------
 *  TrackStyle
 * ------------------------------------------------------------------------ */

QString TrackStyle::Info::displayName() const
{
    QString name = manufacturer.isEmpty() ? QFileInfo(path).completeBaseName() : manufacturer + " " + type;
    if(!author.isEmpty() && author != "Unset") name += " (" + author + ")";
    return name;
}

bool TrackStyle::load(const QString &filePath)
{
    QFile file(filePath);
    if(!file.open(QIODevice::ReadOnly | QIODevice::Text)) return false;
    QTextStream in(&file);

    const QString version = in.readLine().trimmed();
    if(version != "FVD_TRACK_V1" && version != "FVD_STYLE_V1" && version != "FVD_STYLE_V2") return false;

    path = filePath;
    info = Info();
    info.path = filePath;
    info.clearance = filePath.contains("clearance_envelopes");
    extrusions.clear();
    assets.clear();
    const QString baseDir = QFileInfo(filePath).path() + "/";

    while(!in.atEnd())
    {
        const QString line = in.readLine().trimmed();
        if(line.isEmpty()) continue;
        const QString tag = line.section(' ', 0, 0);
        const QString rest = line.section(' ', 1);

        if(tag == "AUTHOR") info.author = quotedValue(rest);
        else if(tag == "MANUFACTURER") info.manufacturer = quotedValue(rest);
        else if(tag == "TYPE" || tag == "COASTER_TYPE")
        {
            info.type = quotedValue(rest);
            if(info.type == "Wooden*") info.type = "Wooden";
        }
        else if(tag == "EXTRUSION")
        {
            const QStringList v = rest.split(' ', Qt::SkipEmptyParts);
            if(v.size() < 5) continue;
            Extrusion e;
            e.shape = v[0].toInt() == Box ? Box : Cylinder;
            e.size = glm::vec2(v[1].toFloat(), v[2].toFloat());
            e.offset = glm::vec2(v[3].toFloat(), v[4].toFloat());
            extrusions.append(e);
        }
        else if(tag == "ASSET")
        {
            // ASSET "file.glb" start end interval r g b [fullLayout toEnd smooth]
            const int q1 = rest.indexOf('"');
            const int q2 = rest.lastIndexOf('"');
            if(q1 < 0 || q2 <= q1) continue;
            const QStringList v = rest.mid(q2 + 1).split(' ', Qt::SkipEmptyParts);
            if(v.size() < 6) continue;
            Asset a;
            a.file = baseDir + rest.mid(q1 + 1, q2 - q1 - 1);
            a.startDist = v[0].toFloat();
            a.endDist = v[1].toFloat();
            a.interval = std::max(0.01f, v[2].toFloat());
            a.color = glm::vec3(v[3].toFloat(), v[4].toFloat(), v[5].toFloat());
            if(v.size() >= 8 && v[7].toInt() != 0) a.endDist = -1.f;   // "to end" flag
            if(v.size() >= 9) a.smoothAlongSpline = v[8].toInt() != 0;
            assets.append(a);
        }
    }
    return true;
}

QList<TrackStyle::Info> TrackStyle::available()
{
    QList<Info> list;
    const QStringList roots = {
        ":/track_styles",
        QCoreApplication::applicationDirPath() + "/track_styles"
    };
    for(const QString &root : roots)
    {
        QDirIterator it(root, { "*.fvdtrack" }, QDir::Files, QDirIterator::Subdirectories);
        while(it.hasNext())
        {
            TrackStyle style;
            if(style.load(it.next())) list.append(style.info);
        }
    }
    std::sort(list.begin(), list.end(), [](const Info &a, const Info &b) {
        if(a.clearance != b.clearance) return !a.clearance;
        return a.displayName().compare(b.displayName(), Qt::CaseInsensitive) < 0;
    });
    return list;
}

const StyleModel *TrackStyle::model(const QString &path)
{
    static QHash<QString, std::shared_ptr<StyleModel>> cache;
    auto it = cache.find(path);
    if(it == cache.end())
    {
        auto m = std::make_shared<StyleModel>();
        m->load(path);
        it = cache.insert(path, m);
    }
    return it.value()->valid ? it.value().get() : nullptr;
}

const StyleModel *TrackStyle::primitive(int shape, int meshQuality)
{
    static std::unique_ptr<StyleModel> cache[2][4];
    meshQuality = std::clamp(meshQuality, 0, 3);
    shape = shape == Box ? Box : Cylinder;
    std::unique_ptr<StyleModel> &slot = cache[shape][meshQuality];
    if(slot) return slot.get();

    static const int sidesFor[4] = { 8, 12, 16, 24 };
    static const int ringsFor[4] = { 5, 10, 20, 30 };
    const int sides = sidesFor[meshQuality];
    const int rings = ringsFor[meshQuality];

    // Unit primitives, one meter long in Z; instances scale them in X/Y.
    slot.reset(new StyleModel());
    StyleModel &m = *slot;
    if(shape == Cylinder)
    {
        for(int r = 0; r <= rings; ++r)
        {
            const float z = float(r) / rings;
            for(int s = 0; s < sides; ++s)
            {
                const float angle = float(s) * 2.f * float(M_PI) / sides;
                StyleVertex v;
                v.pos = glm::vec3(std::cos(angle), std::sin(angle), z);
                v.normal = glm::vec3(std::cos(angle), std::sin(angle), 0.f);
                v.uv = glm::vec2(float(s) / sides, z);
                v.faceRefZ = 0.f;
                m.vertices.append(v);
            }
        }
        for(int r = 0; r < rings; ++r)
        {
            for(int s = 0; s < sides; ++s)
            {
                const quint32 i0 = r * sides + s, i1 = r * sides + (s + 1) % sides;
                const quint32 i2 = (r + 1) * sides + s, i3 = (r + 1) * sides + (s + 1) % sides;
                m.indices << i0 << i2 << i1 << i1 << i2 << i3;
            }
        }
    }
    else
    {
        const glm::vec3 n[4] = { glm::vec3(0, -1, 0), glm::vec3(1, 0, 0), glm::vec3(0, 1, 0), glm::vec3(-1, 0, 0) };
        for(int r = 0; r <= rings; ++r)
        {
            const float z = float(r) / rings;
            const glm::vec3 p[4] = { glm::vec3(-1, -1, z), glm::vec3(1, -1, z), glm::vec3(1, 1, z), glm::vec3(-1, 1, z) };
            for(int f = 0; f < 4; ++f)
            {
                StyleVertex a, b;
                a.pos = p[f];
                b.pos = p[(f + 1) % 4];
                a.normal = b.normal = n[f];
                a.uv = glm::vec2(0.f, z);
                b.uv = glm::vec2(1.f, z);
                a.faceRefZ = b.faceRefZ = 0.f;
                m.vertices << a << b;
            }
        }
        for(int r = 0; r < rings; ++r)
        {
            for(int f = 0; f < 4; ++f)
            {
                const quint32 base = r * 8 + f * 2, next = (r + 1) * 8 + f * 2;
                m.indices << base << next << base + 1 << base + 1 << next << next + 1;
            }
        }
    }
    // Expand to a plain triangle list like the loaded models.
    QVector<StyleVertex> expanded;
    expanded.reserve(m.indices.size());
    for(quint32 i : m.indices) expanded.append(m.vertices[i]);
    m.vertices = expanded;
    m.indices.resize(m.vertices.size());
    for(int i = 0; i < m.indices.size(); ++i) m.indices[i] = quint32(i);
    computeFaceRefZ(m);
    m.indices.clear();
    m.minZ = 0.f;
    m.valid = true;
    return slot.get();
}

/* ---------------------------------------------------------------------------
 *  Coaster presets
 * ------------------------------------------------------------------------ */

const CoasterPreset coasterPresets[] = {
    { "4D", 0.95f, 1.22f },
    { "Classic Steel Looping", 1.1f, 0.9f },
    { "Classic Steel Looping (modern)", 1.1f, 0.9f },
    { "Corkscrew", 0.8f, 1.22f },
    { "Gerstlauer Bobsled", 1.0f, 0.8f },
    { "Gerstlauer Euro-Fighter", 1.1f, 1.32f },
    { "Gerstlauer Euro-Fighter 2", 1.1f, 1.32f },
    { "Gerstlauer Infinity", 1.3f, 1.32f },
    { "Gerstlauer Infinity 2", 1.3f, 1.32f },
    { "Gravity Group Timberliner", 1.0f, 1.11f },
    { "Hybrid", 1.0f, 1.09f },
    { "Hybrid (launched)", 1.0f, 1.0f },
    { "Hyper (2 across)", 0.9f, 0.9f },
    { "Hyper (4 across)", 1.1f, 1.21f },
    { "Hyper (4 across, staggered)", 1.1f, 1.21f },
    { "Hyper (4 stag, scoops)", 1.1f, 1.21f },
    { "Inverted (2 across)", -0.9f, 1.21f },
    { "Inverted (4 across)", -1.1f, 1.21f },
    { "Inverted (face-to-face)", -0.9f, 1.21f },
    { "Inverted Impulse", -1.15f, 0.9f },
    { "LIM Launched", 1.1f, 1.0f },
    { "Mack Launched", 1.5f, 1.06f },
    { "Maurer S\xC3\xB6hne Spinning", 1.15f, 0.7f },
    { "Maurer S\xC3\xB6hne X-Car", 1.3f, 1.0f },
    { "Rocket", 1.1f, 0.9f },
    { "Suspended", -1.7f, 0.61f },
    { "Twisted Dive", 1.8f, 1.83f },
    { "Twisted Dive (no scoops)", 1.8f, 1.83f },
    { "Twisted Floorless", 1.3f, 1.21f },
    { "Twisted Flying", -1.1f, 1.21f },
    { "Twisted Sitdown", 1.15f, 1.21f },
    { "Twisted Stand-up", 1.6f, 1.21f },
    { "Twisted Wing", 0.5f, 1.21f },
    { "Vekoma Flying Dutchman", -0.8f, 1.21f },
    { "Vekoma Minetrain", 1.2f, 0.9f },
    { "Vekoma Minetrain (with loco.)", 1.2f, 0.9f },
    { "Vekoma MK1101", 1.25f, 1.1f },
    { "Vekoma Motorbike", 1.1f, 0.9f },
    { "Wooden", 1.0f, 1.09f },
    { "Zamperla Twister", 1.1f, 0.8f },
};
const int coasterPresetCount = int(sizeof(coasterPresets) / sizeof(coasterPresets[0]));
