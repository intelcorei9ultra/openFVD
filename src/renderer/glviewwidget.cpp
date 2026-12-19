/*
#    FVD++, an advanced coaster design tool for NoLimits
#    Copyright (C) 2012-2015, Stephan "Lenny" Alt <alt.stephan@web.de>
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

#include "glviewwidget.h"

#include "mainwindow.h"
#include <QMouseEvent>
#include <QKeyEvent>
#include <QWheelEvent>
#include <QFile>
#include <rhi/qshaderbaker.h>
#include "optionsmenu.h"
#include "graphwidget.h"
#include "trackmesh.h"
#include "trackstyle.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>


#define FFAR (4000.f)
#define FNEAR (0.1f)

#define FLOOR_VERTICES (31)
#define QUAD_VERTICES (4)
#define SUPPORT_VERTICES (61)

extern MainWindow* gloParent;

namespace {

QShader bakeShader(const QString &path, QShader::Stage stage)
{
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly))
    {
        qCritical() << "Could not open shader" << path;
        return QShader();
    }
    QShaderBaker baker;
    baker.setGeneratedShaderVariants({ QShader::StandardShader });
    baker.setGeneratedShaders({ QShaderBaker::GeneratedShader(QShader::SpirvShader, QShaderVersion(100)) });
    baker.setSourceString(file.readAll(), stage, path);
    QShader shader = baker.bake();
    if(!shader.isValid())
    {
        qCritical() << "Shader compile error:" << path;
        qCritical() << baker.errorMessage();
    }
    return shader;
}

// QGLWidget::convertToGLFormat() flipped images vertically. Keep that row
// order so textures are sampled exactly as before.
QImage toTextureImage(const QImage &image)
{
    return image.convertToFormat(QImage::Format_RGBA8888).mirrored(false, true);
}

glm::vec4 colorToVec(const QColor &color)
{
    return glm::vec4(color.red()/255.f, color.green()/255.f, color.blue()/255.f, 1.f);
}

} // namespace

glViewWidget::glViewWidget(QWidget *parent) : QRhiWidget(parent)
{
    setApi(QRhiWidget::Api::Vulkan);
    setSampleCount(4);
    setMouseTracking(true);

    curTrackShader = 0;
    povMode = false;
    povNode = NULL;
    paintMode = true;
    moveMode = false;
    povPos = 0;
    cameraMov = glm::vec4(0.0f, 0.0f, 0.0f, 0.0f);
    mSec = 0.0;
    hasChanged = false;
    cameraPos = glm::vec3(0.0f, 10.0f, 20.0f);

    freeFlyPos = glm::vec3(0.0f, 10.0f, 20.0f);
    freeFlyDir = glm::vec3(0.0f, 0.0f, -1.0f);
    freeFlySide = glm::vec3(1.0f, 0.0f, 0.0f);
    cameraDir = glm::vec3(0.0f, 0.0f, -1.0f);
    cameraJump = 0;
    cameraBoost = 1.0f;
    clearColor = QColor(80, 140, 160);

    ProjectionModelMatrix = glm::mat4(1.f);
    ModelMatrix = glm::mat4(1.f);
    ProjectionMatrix = glm::mat4(1.f);
    clipSpaceCorr = glm::mat4(1.f);

    drawBorder = 0;
    viewPortWidth = 1;
    viewPortHeight = 1;
    renderTime = 0.f;
    fov = 90.f;
    shadowMode = 0;
    floorOpacity = 0.8f;
    initialized = false;
    ready = false;
    lightDir = glm::normalize(glm::vec3(0, -1, 0));
    sunMatrix = glm::mat4(1.f);
    sunParams = glm::vec4(0.f);
    sunBias = 0.f;
    m_sunTex = nullptr;
    m_sunDs = nullptr;
    m_sunRt = nullptr;
    m_sunRp = nullptr;
    m_sunReady = false;
    m_srbStyleShadowLayout = nullptr;

    m_rhi = nullptr;
    m_ubuf = nullptr;
    m_uniformSlotSize = 0;
    m_floorVbuf = nullptr;
    m_quadVbuf = nullptr;
    m_rasterTexture = nullptr;
    m_floorTexture = nullptr;
    m_metalTexture = nullptr;
    m_skyTexture = nullptr;
    m_nearestClamp = nullptr;
    m_linearRepeat = nullptr;
    m_linearMirror = nullptr;
    m_cubeSampler = nullptr;
    m_shadowTex = nullptr;
    m_shadowDs = nullptr;
    m_shadowRt = nullptr;
    m_shadowRp = nullptr;
    m_normalTex = nullptr;
    m_normalDs = nullptr;
    m_normalRt = nullptr;
    m_normalRp = nullptr;
    m_occlusionTex = nullptr;
    m_occlusionRt = nullptr;
    m_occlusionRp = nullptr;
    m_srbPlain = nullptr;
    m_srbTrack = nullptr;
    m_srbFloor = nullptr;
    m_srbSky = nullptr;
    m_srbOcclusion = nullptr;
    m_srbStyleLayout = nullptr;
    m_styleDummyBuf = nullptr;
    m_srbGeneration = 1;
}

glViewWidget::~glViewWidget()
{
    releaseAll();
}

/* ---------------------------------------------------------------------------
 *  Resource setup
 * ------------------------------------------------------------------------ */

void glViewWidget::initialize(QRhiCommandBuffer *cb)
{
    if(m_rhi != rhi())
    {
        releaseAll();
        m_rhi = rhi();
    }
    if(!m_rhi) return;

    if(!initialized)
    {
        QRhiResourceUpdateBatch *u = m_rhi->nextResourceUpdateBatch();
        createResources();
        createStaticMeshes(u);
        createTextures(u);
        cb->resourceUpdate(u);
        initialized = true;
    }

    const QSize size = renderTarget()->pixelSize();
    if(size.isEmpty())
    {
        ready = false;
        return;
    }
    viewPortWidth = qMax(1, size.width());
    viewPortHeight = qMax(1, size.height());
    if(size != m_offscreenSize)
    {
        resizeOffscreenTargets(size);
    }

    bool shadersValid = true;
    for(int i = 0; i < ProgCount; ++i)
    {
        shadersValid = shadersValid && m_vs[i].isValid() && m_fs[i].isValid();
    }
    ready = shadersValid;
}

void glViewWidget::releaseResources()
{
    releaseAll();
}

void glViewWidget::createResources()
{
    clipSpaceCorr = glm::make_mat4(m_rhi->clipSpaceCorrMatrix().constData());

    const QRhiDriverInfo info = m_rhi->driverInfo();
    rendererString = QString("%1 (%2)").arg(QString::fromUtf8(info.deviceName), QString::fromLatin1(m_rhi->backendName()));
    qDebug("found graphics device:");
    qDebug("Backend: %s", m_rhi->backendName());
    qDebug("Device: %s", info.deviceName.constData());
    qDebug("Samples: %d", sampleCount());

    const char* vertexNames[ProgCount] = { "track", "floor", "sky", "normals", "occlusion", "simpleSM", "sunDepth",
                                           "style", "style", "style", "style" };
    const char* fragmentNames[ProgCount] = { "track", "floor", "sky", "normals", "occlusion", "simpleSM", "sunDepth",
                                             "track", "normals", "sunDepth", "simpleSM" };
    for(int i = 0; i < ProgCount; ++i)
    {
        m_vs[i] = bakeShader(QString(":/shaders/%1.vert").arg(vertexNames[i]), QShader::VertexStage);
        m_fs[i] = bakeShader(QString(":/shaders/%1.frag").arg(fragmentNames[i]), QShader::FragmentStage);
    }

    m_uniformSlotSize = m_rhi->ubufAligned(sizeof(SceneUniforms));
    m_ubuf = m_rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer, 256 * m_uniformSlotSize);
    m_ubuf->create();

    m_nearestClamp = m_rhi->newSampler(QRhiSampler::Nearest, QRhiSampler::Nearest, QRhiSampler::None,
                                       QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge);
    m_nearestClamp->create();
    m_linearRepeat = m_rhi->newSampler(QRhiSampler::Linear, QRhiSampler::Linear, QRhiSampler::Linear,
                                       QRhiSampler::Repeat, QRhiSampler::Repeat);
    m_linearRepeat->create();
    m_linearMirror = m_rhi->newSampler(QRhiSampler::Linear, QRhiSampler::Linear, QRhiSampler::Linear,
                                       QRhiSampler::Mirror, QRhiSampler::Mirror);
    m_linearMirror->create();
    m_cubeSampler = m_rhi->newSampler(QRhiSampler::Linear, QRhiSampler::Linear, QRhiSampler::Linear,
                                      QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge, QRhiSampler::ClampToEdge);
    m_cubeSampler->create();

    m_srbPlain = m_rhi->newShaderResourceBindings();
    m_srbTrack = m_rhi->newShaderResourceBindings();
    m_srbFloor = m_rhi->newShaderResourceBindings();
    m_srbSky = m_rhi->newShaderResourceBindings();
    m_srbOcclusion = m_rhi->newShaderResourceBindings();
    m_srbStyleLayout = m_rhi->newShaderResourceBindings();
    m_srbStyleShadowLayout = m_rhi->newShaderResourceBindings();

    // Stands in for a track's spline buffer when building the style layout.
    m_styleDummyBuf = m_rhi->newBuffer(QRhiBuffer::Static, QRhiBuffer::StorageBuffer, sizeof(stylesample_t));
    m_styleDummyBuf->create();

    // Sun shadow map. It covers all tracks (updateSunMatrix), so it is large.
    const int sunSize = qMin(4096, m_rhi->resourceLimit(QRhi::TextureSizeMax));
    const QRhiTexture::Format sunFormat = m_rhi->isTextureFormatSupported(QRhiTexture::R32F) ? QRhiTexture::R32F : QRhiTexture::R16F;
    m_sunTex = m_rhi->newTexture(sunFormat, QSize(sunSize, sunSize), 1, QRhiTexture::RenderTarget);
    m_sunTex->create();
    m_sunDs = m_rhi->newRenderBuffer(QRhiRenderBuffer::DepthStencil, QSize(sunSize, sunSize), 1);
    m_sunDs->create();
    QRhiTextureRenderTargetDescription sunDesc{ QRhiColorAttachment(m_sunTex) };
    sunDesc.setDepthStencilBuffer(m_sunDs);
    m_sunRt = m_rhi->newTextureRenderTarget(sunDesc);
    m_sunRp = m_sunRt->newCompatibleRenderPassDescriptor();
    m_sunRt->setRenderPassDescriptor(m_sunRp);
    m_sunRt->create();
    m_sunReady = false;
}

void glViewWidget::createStaticMeshes(QRhiResourceUpdateBatch *u)
{
    const float a = 8000.f;
    const float b = 200.f;

    // uploadStaticBuffer() copies the data, so locals are fine here
    const float floor[FLOOR_VERTICES*6] = {
                         -a, 0.f, +a, 0.f, 0.5f, 0.f,
                         -a, 0.f, +b, 0.f, 0.5f, 0.f,
                         -b, 0.f, +a, 0.f, 0.5f, 0.f,
                         -b, 0.f, +b, 0.f, 0.5f, 0.f,
                         +b, 0.f, +a, 0.f, 0.5f, 0.f,
                         +b, 0.f, +b, 0.f, 0.5f, 0.f,
                         +a, 0.f, +a, 0.f, 0.5f, 0.f,
                         +a, 0.f, +b, 0.f, 0.5f, 0.f,
                         +a, 0.f, +b, 0.f, 0.5f, 0.f,
                         +b, 0.f, +b, 0.f, 0.5f, 0.f,

                         +a, 0.f, -b, 0.f, 0.5f, 0.f,
                         +b, 0.f, -b, 0.f, 0.5f, 0.f,
                         +a, 0.f, -a, 0.f, 0.5f, 0.f,
                         +b, 0.f, -a, 0.f, 0.5f, 0.f,
                         +b, 0.f, -b, 0.f, 0.5f, 0.f,

                         -b, 0.f, -a, 0.f, 0.5f, 0.f,
                         -b, 0.f, -b, 0.f, 0.5f, 0.f,
                         -a, 0.f, -a, 0.f, 0.5f, 0.f,
                         -a, 0.f, -b, 0.f, 0.5f, 0.f,
                         -a, 0.f, -b, 0.f, 0.5f, 0.f,
                         -b, 0.f, -b, 0.f, 0.5f, 0.f,

                         -a, 0.f, +b, 0.f, 0.5f, 0.f,
                         -b, 0.f, +b, 0.f, 0.5f, 0.f,
                         -b, 0.f, +b, 0.f, 0.5f, 0.f,
                         -b, 0.f, -b, 0.f, 0.5f, 0.f,
                         0.f, 0.f, 0.f, 0.f, 0.5f, 0.f,
                         +b, 0.f, -b, 0.f, 0.5f, 0.f,
                         0.f, 0.f, 0.f, 0.f, 0.5f, 0.f,
                         +b, 0.f, +b, 0.f, 0.5f, 0.f,
                         0.f, 0.f, 0.f, 0.f, 0.5f, 0.f,
                         -b, 0.f, +b, 0.f, 0.5f, 0.f
                        };

    // full screen quad in normalized device coordinates (triangle strip)
    const float quad[QUAD_VERTICES*3] = {1.f, 1.f, 0.9999f,
                                                1.f, -1.f, 0.9999f,
                                                -1.f, 1.f, 0.9999f,
                                                -1.f, -1.f, 0.9999f};

    m_floorVbuf = m_rhi->newBuffer(QRhiBuffer::Immutable, QRhiBuffer::VertexBuffer, sizeof(floor));
    m_floorVbuf->create();
    u->uploadStaticBuffer(m_floorVbuf, floor);

    m_quadVbuf = m_rhi->newBuffer(QRhiBuffer::Immutable, QRhiBuffer::VertexBuffer, sizeof(quad));
    m_quadVbuf->create();
    u->uploadStaticBuffer(m_quadVbuf, quad);
}

QRhiTexture *glViewWidget::textureFromImage(const QImage &image, QRhiResourceUpdateBatch *u)
{
    const QImage img = toTextureImage(image);
    QRhiTexture *tex = m_rhi->newTexture(QRhiTexture::RGBA8, img.size(), 1,
                                         QRhiTexture::MipMapped | QRhiTexture::UsedWithGenerateMips);
    tex->create();
    u->uploadTexture(tex, img);
    u->generateMips(tex);
    return tex;
}

QRhiTexture *glViewWidget::cubeTextureFromFiles(const char *negx, const char *negy, const char *negz,
                                                const char *posx, const char *posy, const char *posz,
                                                QRhiResourceUpdateBatch *u)
{
    // Same face assignment as the OpenGL renderer had.
    const char* faces[6] = { negz, posz, negy, posy, posx, negx }; // +X, -X, +Y, -Y, +Z, -Z
    QImage images[6];
    for(int i = 0; i < 6; ++i)
    {
        QImage img;
        const bool loaded = img.load(faces[i]);
        lenAssert(loaded);
        images[i] = toTextureImage(img);
    }

    QRhiTexture *tex = m_rhi->newTexture(QRhiTexture::RGBA8, images[0].size(), 1,
                                         QRhiTexture::CubeMap | QRhiTexture::MipMapped | QRhiTexture::UsedWithGenerateMips);
    tex->create();
    QRhiTextureUploadDescription desc({
        QRhiTextureUploadEntry(0, 0, QRhiTextureSubresourceUploadDescription(images[0])),
        QRhiTextureUploadEntry(1, 0, QRhiTextureSubresourceUploadDescription(images[1])),
        QRhiTextureUploadEntry(2, 0, QRhiTextureSubresourceUploadDescription(images[2])),
        QRhiTextureUploadEntry(3, 0, QRhiTextureSubresourceUploadDescription(images[3])),
        QRhiTextureUploadEntry(4, 0, QRhiTextureSubresourceUploadDescription(images[4])),
        QRhiTextureUploadEntry(5, 0, QRhiTextureSubresourceUploadDescription(images[5]))
    });
    u->uploadTexture(tex, desc);
    u->generateMips(tex);
    return tex;
}

void glViewWidget::createTextures(QRhiResourceUpdateBatch *u)
{
#define RASTER_SIZE (600)
    QImage raster(RASTER_SIZE, RASTER_SIZE, QImage::Format_ARGB32);

    for(int i = 0; i < RASTER_SIZE; ++i)
    {
        for(int j = 0; j < RASTER_SIZE; ++j)
        {
            double major = std::min(fabs(i-RASTER_SIZE/2.f), fabs(j-RASTER_SIZE/2.f))/(RASTER_SIZE/2.f);
            double minor = std::min((double)std::min(fabs(((i+(RASTER_SIZE/20))%(RASTER_SIZE/10)-(RASTER_SIZE/20.f))), fabs(((j+(RASTER_SIZE/20))%(RASTER_SIZE/10)-(RASTER_SIZE/20.f)))), 1.);
            major = 1-major;
            minor = 1-minor;
            for(int k = 0; k < 9; ++k)
            {
                major *= major;
                minor *= minor;
            }
            major = 1-major;
            minor = 1-0.5*minor;
            major *= 255;
            minor *= 255;
            double col = std::min(major, minor);
            raster.setPixel(i, j, 0xff000000 + ((int)col<<16) + ((int)col<<8) + (int)col);
        }
    }
    m_rasterTexture = textureFromImage(raster, u);

    if(pendingGroundTexture.isNull())
    {
        pendingGroundTexture.load(":/background.png");
    }
    m_floorTexture = textureFromImage(pendingGroundTexture, u);
    pendingGroundTexture = QImage();

    m_skyTexture = cubeTextureFromFiles(":/sky/negx.jpg", ":/sky/negy.jpg", ":/sky/negz.jpg",
                                        ":/sky/posx.jpg", ":/sky/posy.jpg", ":/sky/posz.jpg", u);

    QImage metal;
    const bool loaded = metal.load(":/metal.png");
    lenAssert(loaded);
    m_metalTexture = textureFromImage(metal, u);
}

void glViewWidget::resizeOffscreenTargets(const QSize &size)
{
    if(!m_shadowRt)
    {
        m_shadowTex = m_rhi->newTexture(QRhiTexture::R8, size, 1, QRhiTexture::RenderTarget);
        m_shadowTex->create();
        m_shadowDs = m_rhi->newRenderBuffer(QRhiRenderBuffer::DepthStencil, size, 1);
        m_shadowDs->create();
        QRhiTextureRenderTargetDescription shadowDesc{ QRhiColorAttachment(m_shadowTex) };
        shadowDesc.setDepthStencilBuffer(m_shadowDs);
        m_shadowRt = m_rhi->newTextureRenderTarget(shadowDesc);
        m_shadowRp = m_shadowRt->newCompatibleRenderPassDescriptor();
        m_shadowRt->setRenderPassDescriptor(m_shadowRp);
        m_shadowRt->create();

        m_normalTex = m_rhi->newTexture(QRhiTexture::RGBA16F, size, 1, QRhiTexture::RenderTarget);
        m_normalTex->create();
        m_normalDs = m_rhi->newRenderBuffer(QRhiRenderBuffer::DepthStencil, size, 1);
        m_normalDs->create();
        QRhiTextureRenderTargetDescription normalDesc{ QRhiColorAttachment(m_normalTex) };
        normalDesc.setDepthStencilBuffer(m_normalDs);
        m_normalRt = m_rhi->newTextureRenderTarget(normalDesc);
        m_normalRp = m_normalRt->newCompatibleRenderPassDescriptor();
        m_normalRt->setRenderPassDescriptor(m_normalRp);
        m_normalRt->create();

        m_occlusionTex = m_rhi->newTexture(QRhiTexture::R8, size, 1, QRhiTexture::RenderTarget);
        m_occlusionTex->create();
        m_occlusionRt = m_rhi->newTextureRenderTarget({ QRhiColorAttachment(m_occlusionTex) });
        m_occlusionRp = m_occlusionRt->newCompatibleRenderPassDescriptor();
        m_occlusionRt->setRenderPassDescriptor(m_occlusionRp);
        m_occlusionRt->create();
    }
    else
    {
        m_shadowTex->setPixelSize(size);
        m_shadowTex->create();
        m_shadowDs->setPixelSize(size);
        m_shadowDs->create();
        m_shadowRt->create();

        m_normalTex->setPixelSize(size);
        m_normalTex->create();
        m_normalDs->setPixelSize(size);
        m_normalDs->create();
        m_normalRt->create();

        m_occlusionTex->setPixelSize(size);
        m_occlusionTex->create();
        m_occlusionRt->create();
    }
    m_offscreenSize = size;
    rebuildShaderResourceBindings();
}

void glViewWidget::rebuildShaderResourceBindings()
{
    const QRhiShaderResourceBinding::StageFlags stages = QRhiShaderResourceBinding::VertexStage | QRhiShaderResourceBinding::FragmentStage;
    const QRhiShaderResourceBinding::StageFlags frag = QRhiShaderResourceBinding::FragmentStage;
    const QRhiShaderResourceBinding ubo = QRhiShaderResourceBinding::uniformBufferWithDynamicOffset(0, stages, m_ubuf, sizeof(SceneUniforms));

    m_srbPlain->setBindings({ ubo });
    m_srbPlain->create();

    m_srbTrack->setBindings({
        ubo,
        QRhiShaderResourceBinding::sampledTexture(1, frag, m_metalTexture, m_linearMirror),
        QRhiShaderResourceBinding::sampledTexture(2, frag, m_skyTexture, m_cubeSampler),
        QRhiShaderResourceBinding::sampledTexture(3, frag, m_sunTex, m_nearestClamp),
        QRhiShaderResourceBinding::sampledTexture(4, frag, m_occlusionTex, m_nearestClamp)
    });
    m_srbTrack->create();

    m_srbFloor->setBindings({
        ubo,
        QRhiShaderResourceBinding::sampledTexture(1, frag, m_rasterTexture, m_linearRepeat),
        QRhiShaderResourceBinding::sampledTexture(2, frag, m_floorTexture, m_linearMirror),
        QRhiShaderResourceBinding::sampledTexture(3, frag, m_shadowTex, m_nearestClamp)
    });
    m_srbFloor->create();

    m_srbSky->setBindings({
        ubo,
        QRhiShaderResourceBinding::sampledTexture(1, frag, m_skyTexture, m_cubeSampler)
    });
    m_srbSky->create();

    m_srbOcclusion->setBindings({
        ubo,
        QRhiShaderResourceBinding::sampledTexture(1, frag, m_normalTex, m_nearestClamp)
    });
    m_srbOcclusion->create();

    const QVector<QRhiShaderResourceBinding> layoutBindings = styleBindings(m_styleDummyBuf, false);
    m_srbStyleLayout->setBindings(layoutBindings.cbegin(), layoutBindings.cend());
    m_srbStyleLayout->create();
    const QVector<QRhiShaderResourceBinding> shadowLayoutBindings = styleBindings(m_styleDummyBuf, true);
    m_srbStyleShadowLayout->setBindings(shadowLayoutBindings.cbegin(), shadowLayoutBindings.cend());
    m_srbStyleShadowLayout->create();
    ++m_srbGeneration;  // per-track style bindings reference the textures above
}

// The shadow passes render into m_sunTex and m_shadowTex, so their style
// bindings must not reference those textures.
QVector<QRhiShaderResourceBinding> glViewWidget::styleBindings(QRhiBuffer *spline, bool shadowPass) const
{
    const QRhiShaderResourceBinding::StageFlags stages = QRhiShaderResourceBinding::VertexStage | QRhiShaderResourceBinding::FragmentStage;
    const QRhiShaderResourceBinding::StageFlags frag = QRhiShaderResourceBinding::FragmentStage;
    const QRhiShaderResourceBinding ubo = QRhiShaderResourceBinding::uniformBufferWithDynamicOffset(0, stages, m_ubuf, sizeof(SceneUniforms));
    const QRhiShaderResourceBinding samples = QRhiShaderResourceBinding::bufferLoad(5, QRhiShaderResourceBinding::VertexStage, spline);
    if(shadowPass)
    {
        return { ubo, samples };
    }
    return {
        ubo,
        QRhiShaderResourceBinding::sampledTexture(1, frag, m_metalTexture, m_linearMirror),
        QRhiShaderResourceBinding::sampledTexture(2, frag, m_skyTexture, m_cubeSampler),
        QRhiShaderResourceBinding::sampledTexture(3, frag, m_sunTex, m_nearestClamp),
        QRhiShaderResourceBinding::sampledTexture(4, frag, m_occlusionTex, m_nearestClamp),
        samples
    };
}

QRhiShaderResourceBindings *glViewWidget::styleSrbFor(trackMesh *mesh, bool shadowPass)
{
    QRhiBuffer *spline = mesh->gpu[trackMesh::StyleSpline];
    if(!spline) return nullptr;
    const int i = shadowPass ? 1 : 0;
    if(!mesh->styleSrb[i] || mesh->styleSrbBuffer[i] != spline || mesh->styleSrbGeneration[i] != m_srbGeneration)
    {
        if(mesh->styleSrb[i]) mesh->styleSrb[i]->deleteLater();
        mesh->styleSrb[i] = m_rhi->newShaderResourceBindings();
        const QVector<QRhiShaderResourceBinding> bindings = styleBindings(spline, shadowPass);
        mesh->styleSrb[i]->setBindings(bindings.cbegin(), bindings.cend());
        mesh->styleSrb[i]->create();
        mesh->styleSrbBuffer[i] = spline;
        mesh->styleSrbGeneration[i] = m_srbGeneration;
    }
    return mesh->styleSrb[i];
}

void glViewWidget::releaseAll()
{
    trackMesh::releaseAllGpuBuffers();

    qDeleteAll(m_pipelines);
    m_pipelines.clear();

    QRhiResource* resources[] = {
        m_srbPlain, m_srbTrack, m_srbFloor, m_srbSky, m_srbOcclusion, m_srbStyleLayout, m_srbStyleShadowLayout,
        m_styleDummyBuf,
        m_sunRt, m_sunRp, m_sunTex, m_sunDs,
        m_shadowRt, m_shadowRp, m_shadowTex, m_shadowDs,
        m_normalRt, m_normalRp, m_normalTex, m_normalDs,
        m_occlusionRt, m_occlusionRp, m_occlusionTex,
        m_rasterTexture, m_floorTexture, m_metalTexture, m_skyTexture,
        m_nearestClamp, m_linearRepeat, m_linearMirror, m_cubeSampler,
        m_ubuf, m_floorVbuf, m_quadVbuf
    };
    for(QRhiResource* r : resources)
    {
        delete r;
    }

    qDeleteAll(m_styleModelBufs);
    m_styleModelBufs.clear();
    m_transparentList.clear();

    m_srbPlain = m_srbTrack = m_srbFloor = m_srbSky = m_srbOcclusion = m_srbStyleLayout = m_srbStyleShadowLayout = nullptr;
    m_styleDummyBuf = nullptr;
    m_sunRt = nullptr;
    m_sunRp = nullptr;
    m_sunTex = nullptr;
    m_sunDs = nullptr;
    m_sunReady = false;
    m_shadowRt = m_normalRt = m_occlusionRt = nullptr;
    m_shadowRp = m_normalRp = m_occlusionRp = nullptr;
    m_shadowTex = m_normalTex = m_occlusionTex = nullptr;
    m_shadowDs = m_normalDs = nullptr;
    m_rasterTexture = m_floorTexture = m_metalTexture = m_skyTexture = nullptr;
    m_nearestClamp = m_linearRepeat = m_linearMirror = m_cubeSampler = nullptr;
    m_ubuf = m_floorVbuf = m_quadVbuf = nullptr;

    for(int i = 0; i < ProgCount; ++i)
    {
        m_vs[i] = QShader();
        m_fs[i] = QShader();
    }

    m_offscreenSize = QSize();
    m_rhi = nullptr;
    initialized = false;
    ready = false;
}

QRhiShaderResourceBindings *glViewWidget::srbFor(Program prog)
{
    switch(prog)
    {
    case ProgTrack: return m_srbTrack;
    case ProgFloor: return m_srbFloor;
    case ProgSky: return m_srbSky;
    case ProgOcclusion: return m_srbOcclusion;
    case ProgStyle:
    case ProgStyleNormals: return m_srbStyleLayout;
    case ProgStyleSun:
    case ProgStyleGround: return m_srbStyleShadowLayout;
    default: return m_srbPlain;
    }
}

QRhiGraphicsPipeline *glViewWidget::pipeline(Program prog, QRhiGraphicsPipeline::Topology topology,
                                             VertexFormat format, Target target, PipelineState state)
{
    const quint32 key = quint32(prog) | (quint32(topology) << 4) | (quint32(format) << 8)
                        | (quint32(target) << 12) | (quint32(state) << 16);
    QHash<quint32, QRhiGraphicsPipeline*>::const_iterator it = m_pipelines.constFind(key);
    if(it != m_pipelines.constEnd()) return it.value();

    QRhiGraphicsPipeline *ps = m_rhi->newGraphicsPipeline();
    ps->setShaderStages({
        { QRhiShaderStage::Vertex, m_vs[prog] },
        { QRhiShaderStage::Fragment, m_fs[prog] }
    });

    quint32 stride = 0;
    switch(format)
    {
    case FmtTrack: stride = sizeof(tracknode_t); break;
    case FmtFloor: stride = 6*sizeof(float); break;
    case FmtQuad:  stride = 3*sizeof(float); break;
    case FmtStyle: stride = sizeof(StyleVertex); break;
    }

    // Attribute locations match the old glBindAttribLocation() calls.
    QVector<QRhiVertexInputAttribute> attributes;
    attributes.append(QRhiVertexInputAttribute(0, 0, QRhiVertexInputAttribute::Float3, 0));
    QVector<QRhiVertexInputBinding> bindings = { QRhiVertexInputBinding(stride) };
    if(format == FmtStyle)
    {
        attributes.append(QRhiVertexInputAttribute(0, 7, QRhiVertexInputAttribute::Float3, offsetof(StyleVertex, normal)));
        attributes.append(QRhiVertexInputAttribute(0, 8, QRhiVertexInputAttribute::Float2, offsetof(StyleVertex, uv)));
        attributes.append(QRhiVertexInputAttribute(0, 9, QRhiVertexInputAttribute::Float, offsetof(StyleVertex, faceRefZ)));
        attributes.append(QRhiVertexInputAttribute(1, 10, QRhiVertexInputAttribute::Float, 0));
        bindings.append(QRhiVertexInputBinding(sizeof(float), QRhiVertexInputBinding::PerInstance));
    }
    else if(prog == ProgTrack)
    {
        attributes.append(QRhiVertexInputAttribute(0, 1, QRhiVertexInputAttribute::Float, offsetof(tracknode_t, vel)));
        attributes.append(QRhiVertexInputAttribute(0, 2, QRhiVertexInputAttribute::Float, offsetof(tracknode_t, rollSpeed)));
        attributes.append(QRhiVertexInputAttribute(0, 3, QRhiVertexInputAttribute::Float, offsetof(tracknode_t, yForce)));
        attributes.append(QRhiVertexInputAttribute(0, 4, QRhiVertexInputAttribute::Float, offsetof(tracknode_t, xForce)));
        attributes.append(QRhiVertexInputAttribute(0, 5, QRhiVertexInputAttribute::Float, offsetof(tracknode_t, flexion)));
        attributes.append(QRhiVertexInputAttribute(0, 6, QRhiVertexInputAttribute::Float, offsetof(tracknode_t, selected)));
        attributes.append(QRhiVertexInputAttribute(0, 7, QRhiVertexInputAttribute::Float3, offsetof(tracknode_t, normal)));
        attributes.append(QRhiVertexInputAttribute(0, 8, QRhiVertexInputAttribute::Float2, offsetof(tracknode_t, uv)));
    }
    else if(prog == ProgNormals)
    {
        attributes.append(QRhiVertexInputAttribute(0, 7, QRhiVertexInputAttribute::Float3, offsetof(tracknode_t, normal)));
    }
    QRhiVertexInputLayout layout;
    layout.setBindings(bindings.cbegin(), bindings.cend());
    layout.setAttributes(attributes.cbegin(), attributes.cend());
    ps->setVertexInputLayout(layout);

    ps->setTopology(topology);
    ps->setCullMode(QRhiGraphicsPipeline::None);
    ps->setShaderResourceBindings(srbFor(prog));

    bool hasDepthBuffer = true;
    switch(target)
    {
    case TargetMain:
        ps->setRenderPassDescriptor(renderTarget()->renderPassDescriptor());
        ps->setSampleCount(sampleCount());
        break;
    case TargetShadow:
        ps->setRenderPassDescriptor(m_shadowRp);
        break;
    case TargetNormal:
        ps->setRenderPassDescriptor(m_normalRp);
        break;
    case TargetOcclusion:
        ps->setRenderPassDescriptor(m_occlusionRp);
        hasDepthBuffer = false;
        break;
    case TargetSun:
        ps->setRenderPassDescriptor(m_sunRp);
        break;
    }

    const bool depthTest = hasDepthBuffer && (state == StateDefault || state == StateTransparent);
    ps->setDepthTest(depthTest);
    ps->setDepthWrite(depthTest && state == StateDefault);
    ps->setDepthOp(QRhiGraphicsPipeline::Less);

    if(target == TargetMain)
    {
        // glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA)
        QRhiGraphicsPipeline::TargetBlend blend;
        blend.enable = true;
        blend.srcColor = QRhiGraphicsPipeline::SrcAlpha;
        blend.dstColor = QRhiGraphicsPipeline::OneMinusSrcAlpha;
        blend.srcAlpha = QRhiGraphicsPipeline::SrcAlpha;
        blend.dstAlpha = QRhiGraphicsPipeline::OneMinusSrcAlpha;
        ps->setTargetBlends({ blend });
    }

    if(!ps->create())
    {
        qWarning("Failed to create graphics pipeline 0x%x", key);
    }
    m_pipelines.insert(key, ps);
    return ps;
}

void glViewWidget::uploadMesh(trackMesh *mesh, QRhiResourceUpdateBatch *u)
{
    if(!mesh->gpuDirty) return;
    mesh->gpuDirty = false;

    auto upload = [&](int slot, QRhiBuffer::UsageFlags usage, const void *data, qsizetype bytes)
    {
        QRhiBuffer *&buf = mesh->gpu[slot];
        const quint32 size = quint32(bytes);
        if(size == 0)
        {
            if(buf) buf->deleteLater();
            buf = nullptr;
            return;
        }
        if(buf && buf->size() < size)
        {
            buf->deleteLater();
            buf = nullptr;
        }
        if(!buf)
        {
            buf = m_rhi->newBuffer(QRhiBuffer::Static, usage, size);
            buf->create();
        }
        u->uploadStaticBuffer(buf, 0, size, data);
    };

    // The heartline is drawn with the track shaders, which read every
    // track attribute, so give it the track vertex layout.
    QVector<tracknode_t> heartline(mesh->heartline.size());
    for(int i = 0; i < mesh->heartline.size(); ++i)
    {
        tracknode_t &n = heartline[i];
        n.pos = mesh->heartline[i].pos;
        n.normal = glm::vec3(0.f);
        n.uv = glm::vec2(0.f);
        n.vel = n.rollSpeed = n.yForce = n.xForce = n.flexion = n.selected = 0.f;
        n.node = mesh->heartline[i].node;
    }

    upload(trackMesh::RailVertices, QRhiBuffer::VertexBuffer, mesh->rails.constData(), mesh->rails.size()*sizeof(tracknode_t));
    upload(trackMesh::RailIndices, QRhiBuffer::IndexBuffer, mesh->pipeIndices.constData(), mesh->pipeIndices.size()*sizeof(int));
    upload(trackMesh::CrosstieVertices, QRhiBuffer::VertexBuffer, mesh->crossties.constData(), mesh->crossties.size()*sizeof(tracknode_t));
    upload(trackMesh::SupportVertices, QRhiBuffer::VertexBuffer, mesh->rendersupports.constData(), mesh->rendersupports.size()*sizeof(tracknode_t));
    upload(trackMesh::HeartlineVertices, QRhiBuffer::VertexBuffer, heartline.constData(), heartline.size()*sizeof(tracknode_t));
    // mesh->railshadows etc. (the old shadow volumes) are no longer drawn: the
    // sun shadow map works for any geometry, custom styles included.
    upload(trackMesh::StyleSpline, QRhiBuffer::StorageBuffer, mesh->styleSpline.constData(), mesh->styleSpline.size()*sizeof(stylesample_t));
    upload(trackMesh::StyleInstances, QRhiBuffer::VertexBuffer, mesh->styleInstances.constData(), mesh->styleInstances.size()*sizeof(float));
    uploadStyleModels(mesh, u);
}

// Style meshes are shared between tracks and never change once loaded.
void glViewWidget::uploadStyleModels(trackMesh *mesh, QRhiResourceUpdateBatch *u)
{
    for(const styledraw_t &draw : mesh->styleDraws)
    {
        if(m_styleModelBufs.contains(draw.model)) continue;
        const quint32 size = quint32(draw.model->vertices.size()*sizeof(StyleVertex));
        QRhiBuffer *buf = nullptr;
        if(size)
        {
            buf = m_rhi->newBuffer(QRhiBuffer::Immutable, QRhiBuffer::VertexBuffer, size);
            buf->create();
            u->uploadStaticBuffer(buf, draw.model->vertices.constData());
        }
        m_styleModelBufs.insert(draw.model, buf);
    }
}

void glViewWidget::applyPendingGroundTexture(QRhiResourceUpdateBatch *u)
{
    if(pendingGroundTexture.isNull()) return;

    if(m_floorTexture) m_floorTexture->deleteLater();
    m_floorTexture = textureFromImage(pendingGroundTexture, u);
    pendingGroundTexture = QImage();
    rebuildShaderResourceBindings();
}

/* ---------------------------------------------------------------------------
 *  Frame building
 * ------------------------------------------------------------------------ */

quint32 glViewWidget::allocUniforms(const SceneUniforms &uniforms)
{
    const quint32 offset = quint32(m_uniformData.size());
    m_uniformData.resize(offset + m_uniformSlotSize);
    memcpy(m_uniformData.data() + offset, &uniforms, sizeof(SceneUniforms));
    return offset;
}

SceneUniforms glViewWidget::baseUniforms() const
{
    SceneUniforms s;
    s.projectionMatrix = ProjectionMatrix;
    s.modelMatrix = ModelMatrix;
    s.anchorBase = glm::mat4(1.f);
    s.eyePos = glm::vec4(cameraPos, 1.f);
    s.lightDir = glm::vec4(lightDir, 0.f);
    s.defaultColor = glm::vec4(0.f);
    s.sectionColor = glm::vec4(0.f);
    s.transitionColor = glm::vec4(0.f);
    s.cornerTL = glm::vec4(0.f);
    s.cornerTR = glm::vec4(0.f);
    s.cornerBL = glm::vec4(0.f);
    s.cornerBR = glm::vec4(0.f);
    s.params = glm::vec4(floorOpacity, sunBias, 1.f/viewPortWidth, 1.f/viewPortHeight);
    s.flags = glm::ivec4(curTrackShader, drawBorder, gloParent->mOptions->drawGrid ? 1 : 0, 0);
    s.styleShape = glm::vec4(1.f, 1.f, 0.f, 0.f);
    s.styleParams = glm::vec4(0.f);
    s.styleColor = glm::vec4(0.f, 0.f, 0.f, 1.f);
    s.sunMatrix = sunMatrix;
    s.sunParams = sunParams;
    s.sunParams.x = 0.f;
    return s;
}

glm::mat4 glViewWidget::anchorFor(track *myTrack) const
{
    return glm::translate(myTrack->startPos) * glm::rotate(TO_RAD(myTrack->startYaw-90.f), glm::vec3(0.f, 1.f, 0.f));
}

// View directions at the four screen corners, named by their position in
// normalized device coordinates (TL = (-1, 1)). ProjectionMatrix already
// contains the backend's clip space correction, so render-target textures can
// be addressed with uv = 0.5*(ndc+1) on any backend.
void glViewWidget::computeCorners(SceneUniforms &s) const
{
    const glm::mat4 inverse = glm::inverse(ProjectionModelMatrix);
    auto corner = [&](float x, float y)
    {
        glm::vec4 p = inverse * glm::vec4(x, y, 1, 1);
        p /= p.w;
        return -glm::vec4(glm::normalize(glm::vec3(p)-cameraPos), 0);
    };
    s.cornerTL = corner(-1, 1);
    s.cornerTR = corner(1, 1);
    s.cornerBL = corner(-1, -1);
    s.cornerBR = corner(1, -1);
}

void glViewWidget::addDraw(DrawList &list, QRhiGraphicsPipeline *ps, Program prog, quint32 uniformOffset,
                           QRhiBuffer *vbuf, quint32 count, QRhiBuffer *ibuf, quint32 first)
{
    if(!vbuf || count == 0) return;
    DrawCmd cmd;
    cmd.pipeline = ps;
    cmd.srb = srbFor(prog);
    cmd.uniformOffset = uniformOffset;
    cmd.vbuf = vbuf;
    cmd.ibuf = ibuf;
    cmd.count = count;
    cmd.first = first;
    cmd.instanceBuf = nullptr;
    cmd.instanceOffset = 0;
    cmd.instanceCount = 1;
    cmd.styleMesh = nullptr;
    cmd.styleShadowPass = false;
    list.append(cmd);
}

// Rails, crossties and supports of one track, as drawn by every pass.
void glViewWidget::addTrackGeometry(DrawList &list, trackMesh *mesh, Program prog, Target target,
                                    PipelineState state, quint32 offset, quint32 supportOffset, bool rails)
{
    const bool wire = mesh->isWireframe;
    QRhiGraphicsPipeline *strip = pipeline(prog, wire ? QRhiGraphicsPipeline::LineStrip : QRhiGraphicsPipeline::TriangleStrip,
                                           FmtTrack, target, state);
    if(rails && mesh->gpu[trackMesh::RailIndices])
    {
        for(int i = 0; i < mesh->pipeBorders.size()-1; ++i)
        {
            addDraw(list, strip, prog, offset, mesh->gpu[trackMesh::RailVertices],
                    mesh->pipeBorders[i+1]-mesh->pipeBorders[i], mesh->gpu[trackMesh::RailIndices], mesh->pipeBorders[i]);
        }
    }

    QRhiGraphicsPipeline *tris = pipeline(prog, wire ? QRhiGraphicsPipeline::Lines : QRhiGraphicsPipeline::Triangles,
                                          FmtTrack, target, state);
    if(rails)
    {
        addDraw(list, tris, prog, offset, mesh->gpu[trackMesh::CrosstieVertices], mesh->crossties.size());
    }

    if(wire)
    {
        addDraw(list, tris, prog, supportOffset, mesh->gpu[trackMesh::SupportVertices], mesh->rendersupports.size());
    }
    else
    {
        for(int i = 0; i < mesh->supportsSize; ++i)
        {
            addDraw(list, strip, prog, supportOffset, mesh->gpu[trackMesh::SupportVertices], SUPPORT_VERTICES, nullptr, i*SUPPORT_VERTICES);
        }
    }
}

void glViewWidget::prepareTrack(DrawList &list, trackHandler *_track, bool toNormalMap)
{
    const Program prog = toNormalMap ? ProgNormals : ProgTrack;
    const Target target = toNormalMap ? TargetNormal : TargetMain;

    trackMesh* mesh = _track->mMesh;
    track* myTrack = _track->trackData;

    SceneUniforms s = baseUniforms();
    s.anchorBase = anchorFor(myTrack);
    QColor* tempColor = _track->trackColors;
    s.defaultColor = colorToVec(tempColor[0]);
    s.sectionColor = colorToVec(tempColor[1]);
    s.transitionColor = colorToVec(tempColor[2]);
    const quint32 base = allocUniforms(s);

    if(myTrack->drawHeartline != 2 && myTrack->lSections.size()!=0)
    {
        prepareStyle(list, _track, s, toNormalMap);
        s.defaultColor = mesh->isWireframe ? glm::vec4(0.6f, 0.2f, 0.2f, 1.f) : glm::vec4(0.6f, 0.6f, 0.6f, 1.f);
        const quint32 supports = allocUniforms(s);
        addTrackGeometry(list, mesh, prog, target, StateDefault, base, supports, !mesh->replacesRails());
    }

    if(myTrack->drawHeartline != 1)
    {
        s.defaultColor = glm::vec4(0.9f, 0.9f, 0.4f, 1.f);
        const quint32 heart = allocUniforms(s);
        addDraw(list, pipeline(prog, QRhiGraphicsPipeline::LineStrip, FmtTrack, target), prog, heart,
                mesh->gpu[trackMesh::HeartlineVertices], mesh->heartline.size());
    }
}

// Custom style meshes, instanced along the track (shaders/style.vert).
// Clearance envelopes are see-through and go to m_transparentList.
void glViewWidget::prepareStyle(DrawList &list, trackHandler *_track, const SceneUniforms &base, bool toNormalMap)
{
    trackMesh* mesh = _track->mMesh;
    if(mesh->styleDraws.isEmpty() || !mesh->gpu[trackMesh::StyleSpline] || !mesh->gpu[trackMesh::StyleInstances]) return;

    const Program prog = toNormalMap ? ProgStyleNormals : ProgStyle;
    const Target target = toNormalMap ? TargetNormal : TargetMain;
    for(const styledraw_t &draw : mesh->styleDraws)
    {
        if(draw.transparent && toNormalMap) continue;
        QRhiBuffer *vbuf = m_styleModelBufs.value(draw.model);
        if(!vbuf) continue;

        SceneUniforms s = base;
        s.styleShape = draw.shape;
        s.styleParams = glm::vec4(draw.minZ, _track->trackData->fHeart, mesh->styleLength, draw.smooth ? 1.f : 0.f);
        s.styleColor = glm::vec4(draw.color, draw.transparent ? 0.3f : 1.f);
        s.flags.w = draw.useColor ? 1 : 0;

        DrawList &dst = draw.transparent ? m_transparentList : list;
        addDraw(dst, pipeline(prog, QRhiGraphicsPipeline::Triangles, FmtStyle, target,
                              draw.transparent ? StateTransparent : StateDefault),
                prog, allocUniforms(s), vbuf, quint32(draw.model->vertices.size()));
        DrawCmd &cmd = dst.last();
        cmd.instanceBuf = mesh->gpu[trackMesh::StyleInstances];
        cmd.instanceOffset = quint32(draw.firstInstance*sizeof(float));
        cmd.instanceCount = quint32(draw.instanceCount);
        cmd.styleMesh = mesh;
    }
}

// Custom style meshes in one of the shadow passes: ProgStyleGround flattens
// them onto the floor, ProgStyleSun renders their depth into the sun map.
// See-through clearance envelopes cast no shadow.
void glViewWidget::prepareStyleShadow(DrawList &list, trackHandler *_track, const SceneUniforms &base, Program prog, Target target)
{
    trackMesh* mesh = _track->mMesh;
    if(mesh->styleDraws.isEmpty() || !mesh->gpu[trackMesh::StyleSpline] || !mesh->gpu[trackMesh::StyleInstances]) return;

    QRhiGraphicsPipeline *ps = pipeline(prog, QRhiGraphicsPipeline::Triangles, FmtStyle, target,
                                        target == TargetShadow ? StateNoDepth : StateDefault);
    for(const styledraw_t &draw : mesh->styleDraws)
    {
        if(draw.transparent) continue;
        QRhiBuffer *vbuf = m_styleModelBufs.value(draw.model);
        if(!vbuf) continue;

        SceneUniforms s = base;
        s.styleShape = draw.shape;
        s.styleParams = glm::vec4(draw.minZ, _track->trackData->fHeart, mesh->styleLength, draw.smooth ? 1.f : 0.f);
        s.sunParams.x = prog == ProgStyleSun ? 1.f : 2.f;

        addDraw(list, ps, prog, allocUniforms(s), vbuf, quint32(draw.model->vertices.size()));
        DrawCmd &cmd = list.last();
        cmd.instanceBuf = mesh->gpu[trackMesh::StyleInstances];
        cmd.instanceOffset = quint32(draw.firstInstance*sizeof(float));
        cmd.instanceCount = quint32(draw.instanceCount);
        cmd.styleMesh = mesh;
        cmd.styleShadowPass = true;
    }
}

// Floor shadow: whatever is drawn of the track, flattened onto the floor.
void glViewWidget::prepareGroundShadow(DrawList &list, trackHandler *_track)
{
    trackMesh* mesh = _track->mMesh;
    track* myTrack = _track->trackData;

    SceneUniforms s = baseUniforms();
    s.anchorBase = anchorFor(myTrack);
    const quint32 offset = allocUniforms(s);

    if(myTrack->drawHeartline != 2)
    {
        if(myTrack->lSections.size() != 0)
        {
            prepareStyleShadow(list, _track, s, ProgStyleGround, TargetShadow);
        }
        addTrackGeometry(list, mesh, ProgSimpleSM, TargetShadow, StateNoDepth, offset, offset, !mesh->replacesRails());
    }
    else
    {
        addDraw(list, pipeline(ProgSimpleSM, QRhiGraphicsPipeline::LineStrip, FmtTrack, TargetShadow, StateNoDepth),
                ProgSimpleSM, offset, mesh->gpu[trackMesh::HeartlineVertices], mesh->heartline.size());
    }
}

// Sun shadow map: depth of everything that can shadow other track parts.
void glViewWidget::prepareSunShadow(DrawList &list, trackHandler *_track)
{
    trackMesh* mesh = _track->mMesh;
    track* myTrack = _track->trackData;
    if(mesh->isWireframe || myTrack->drawHeartline == 2 || myTrack->lSections.size() == 0) return;

    SceneUniforms s = baseUniforms();
    s.anchorBase = anchorFor(myTrack);
    const quint32 offset = allocUniforms(s);
    addTrackGeometry(list, mesh, ProgSunDepth, TargetSun, StateDefault, offset, offset, !mesh->replacesRails());
    prepareStyleShadow(list, _track, s, ProgStyleSun, TargetSun);
}

// Fits the sun shadow map around every track that is drawn. Returns false
// when there is nothing to cast track shadows.
bool glViewWidget::updateSunMatrix()
{
    glm::vec3 lo(1e30f), hi(-1e30f);
    bool any = false;
    for(trackHandler* handler : gloParent->getTrackList())
    {
        track* t = handler->trackData;
        if(!t->drawTrack || handler->mMesh->isWireframe || t->drawHeartline == 2 || t->lSections.isEmpty()) continue;
        const glm::mat4 anchor = anchorFor(t);
        const int count = t->getNumPoints();
        const int step = std::max(1, count/2000);
        for(int i = 0; i <= count; i += step)
        {
            mnode* node = t->getPoint(std::min(i, count));
            if(!node) continue;
            const glm::vec3 p = glm::vec3(anchor * glm::vec4(node->vPos, 1.f));
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
            any = true;
        }
    }
    if(!any) return false;

    // Room for track styles around the heartline, and supports down to the floor.
    const float margin = 8.f;
    lo -= glm::vec3(margin);
    hi += glm::vec3(margin);
    lo.y = std::min(lo.y, -2.f);

    // Light space: looking along lightDir, the box corners give the extent.
    const glm::vec3 center = 0.5f*(lo + hi);
    const glm::vec3 up = fabs(lightDir.y) > 0.9f ? glm::vec3(0.f, 0.f, -1.f) : glm::vec3(0.f, 1.f, 0.f);
    const glm::mat4 view = glm::lookAt(center - lightDir, center, up);
    glm::vec3 vlo(1e30f), vhi(-1e30f);
    for(int i = 0; i < 8; ++i)
    {
        const glm::vec3 corner((i & 1) ? hi.x : lo.x, (i & 2) ? hi.y : lo.y, (i & 4) ? hi.z : lo.z);
        const glm::vec3 v = glm::vec3(view * glm::vec4(corner, 1.f));
        vlo = glm::min(vlo, v);
        vhi = glm::max(vhi, v);
    }
    // Square texels.
    const float extent = std::max(vhi.x - vlo.x, vhi.y - vlo.y);
    const glm::vec2 mid = 0.5f*(glm::vec2(vlo) + glm::vec2(vhi));
    const float nearPlane = -vhi.z - 1.f;
    const float farPlane = -vlo.z + 1.f;
    const glm::mat4 projection = glm::ortho(mid.x - 0.5f*extent, mid.x + 0.5f*extent,
                                            mid.y - 0.5f*extent, mid.y + 0.5f*extent, nearPlane, farPlane);
    sunMatrix = clipSpaceCorr * projection * view;

    const float size = float(m_sunTex->pixelSize().width());
    const float texel = extent/size;
    sunParams = glm::vec4(0.f, 1.f, 1.f/size, texel);
    // Depth is 0..1 over the light range; keep a couple of centimeters plus a
    // fraction of a texel between a surface and its own shadow.
    sunBias = (0.03f + 0.5f*texel)/(farPlane - nearPlane);
    return true;
}

void glViewWidget::prepareOcclusion(DrawList &normalList, DrawList &occlusionList)
{
    QList<trackHandler*> trackList = gloParent->getTrackList();
    for(int i = 0; i < trackList.size(); ++i)
    {
        if(trackList[i]->trackData->drawTrack && !trackList[i]->mMesh->isWireframe)
        {
            prepareTrack(normalList, trackList[i], true);
        }
    }

    SceneUniforms s = baseUniforms();
    computeCorners(s);
    addDraw(occlusionList, pipeline(ProgOcclusion, QRhiGraphicsPipeline::TriangleStrip, FmtQuad, TargetOcclusion, StateNoDepth),
            ProgOcclusion, allocUniforms(s), m_quadVbuf, QUAD_VERTICES);
}

void glViewWidget::prepareFloor(DrawList &list)
{
    addDraw(list, pipeline(ProgFloor, QRhiGraphicsPipeline::TriangleStrip, FmtFloor, TargetMain),
            ProgFloor, allocUniforms(baseUniforms()), m_floorVbuf, FLOOR_VERTICES);
}

void glViewWidget::prepareSky(DrawList &list)
{
    SceneUniforms s = baseUniforms();
    computeCorners(s);
    addDraw(list, pipeline(ProgSky, QRhiGraphicsPipeline::TriangleStrip, FmtQuad, TargetMain),
            ProgSky, allocUniforms(s), m_quadVbuf, QUAD_VERTICES);
}

void glViewWidget::recordPass(QRhiCommandBuffer *cb, QRhiRenderTarget *rt, const QColor &clear,
                              const DrawList &list, QRhiResourceUpdateBatch *u)
{
    cb->beginPass(rt, clear, QRhiDepthStencilClearValue(1.0f, 0), u);
    const QSize size = rt->pixelSize();
    QRhiGraphicsPipeline *bound = nullptr;
    for(const DrawCmd &d : list)
    {
        if(d.pipeline != bound)
        {
            cb->setGraphicsPipeline(d.pipeline);
            cb->setViewport(QRhiViewport(0, 0, size.width(), size.height()));
            bound = d.pipeline;
        }
        const QRhiCommandBuffer::DynamicOffset dynamicOffset(0, d.uniformOffset);
        QRhiShaderResourceBindings *srb = d.styleMesh ? styleSrbFor(d.styleMesh, d.styleShadowPass) : d.srb;
        if(!srb) continue;
        cb->setShaderResources(srb, 1, &dynamicOffset);
        const QRhiCommandBuffer::VertexInput vertexInput(d.vbuf, 0);
        if(d.instanceBuf)
        {
            const QRhiCommandBuffer::VertexInput inputs[2] = { vertexInput, { d.instanceBuf, d.instanceOffset } };
            cb->setVertexInput(0, 2, inputs);
            cb->draw(d.count, d.instanceCount);
        }
        else if(d.ibuf)
        {
            cb->setVertexInput(0, 1, &vertexInput, d.ibuf, 0, QRhiCommandBuffer::IndexUInt32);
            cb->drawIndexed(d.count, 1, d.first);
        }
        else
        {
            cb->setVertexInput(0, 1, &vertexInput);
            cb->draw(d.count, 1, d.first);
        }
    }
    cb->endPass();
}

void glViewWidget::render(QRhiCommandBuffer *cb)
{
    if(!ready) return;
    if(gloParent->mGraphWidget) gloParent->mGraphWidget->setBezPoints();
    if(!paintMode) return;

    fov = gloParent->mOptions->fov;
    shadowMode = gloParent->mOptions->shadowQuality;
    setBackgroundColor(gloParent->mOptions->backgroundColor);

    renderTime = frameTimer.nsecsElapsed()/1000000000.f;
    frameTimer.start();

    moveCamera();
    buildMatrices(0);

    QRhiResourceUpdateBatch *u = m_rhi->nextResourceUpdateBatch();
    applyPendingGroundTexture(u);

    QList<trackHandler*> trackList = gloParent->getTrackList();
    for(int i = 0; i < trackList.size(); ++i)
    {
        if(!trackList[i]->trackData->drawTrack) continue;
        if(!trackList[i]->mMesh->isInit)
        {
            trackList[i]->mMesh->init();
        }
        if(trackList[i]->trackData->hasChanged)
        {
            trackList[i]->mMesh->recolorTrack();
            trackList[i]->trackData->hasChanged = false;
        }
        uploadMesh(trackList[i]->mMesh, u);
    }

    // Every draw gets its own uniform slot, so all uniform data for the frame
    // is collected first and uploaded once before the first pass.
    m_uniformData.clear();
    m_transparentList.clear();
    DrawList sunList, shadowList, normalList, occlusionList, mainList;

    // Shadow quality: low = floor shadows, medium = track parts also shadow
    // each other, high = plus ambient occlusion. The sun matrix goes into
    // every draw's uniforms, so it is set before anything is prepared.
    const bool trackShadows = shadowMode > 0 && updateSunMatrix();
    sunParams.y = trackShadows ? 1.f : 0.f;
    if(!trackShadows) sunBias = 0.f;

    for(int i = 0; i < trackList.size(); ++i)
    {
        if(!trackList[i]->trackData->drawTrack) continue;
        prepareGroundShadow(shadowList, trackList[i]);
        if(trackShadows)
        {
            prepareSunShadow(sunList, trackList[i]);
        }
    }
    if(shadowMode > 1)
    {
        prepareOcclusion(normalList, occlusionList);
    }
    for(int i = 0; i < trackList.size(); ++i)
    {
        if(trackList[i]->trackData->drawTrack)
        {
            prepareTrack(mainList, trackList[i], false);
        }
    }
    prepareFloor(mainList);
    prepareSky(mainList);
    mainList += m_transparentList;

    const quint32 uniformBytes = quint32(m_uniformData.size());
    if(uniformBytes > m_ubuf->size())
    {
        m_ubuf->setSize(qMax(uniformBytes, 2*m_ubuf->size()));
        m_ubuf->create();
        rebuildShaderResourceBindings();
    }
    u->updateDynamicBuffer(m_ubuf, 0, uniformBytes, m_uniformData.constData());

    // The sun map is cleared to the far plane (lit). track.frag binds it in
    // every mode, so it is cleared once even when it is not used.
    if(trackShadows || !m_sunReady)
    {
        recordPass(cb, m_sunRt, QColor::fromRgbF(1.f, 1.f, 1.f, 1.f), sunList, u);
        u = nullptr;
        m_sunReady = true;
    }
    recordPass(cb, m_shadowRt, QColor(255, 255, 255), shadowList, u);
    if(shadowMode > 1)
    {
        recordPass(cb, m_normalRt, QColor::fromRgbF(0.f, 0.f, 0.f, 1.f), normalList, nullptr);
    }
    recordPass(cb, m_occlusionRt, QColor(0, 0, 0), occlusionList, nullptr);
    recordPass(cb, renderTarget(), clearColor, mainList, nullptr);
}

QString glViewWidget::getRendererString()
{
    if(rendererString.isEmpty()) return QString("Vulkan not available");
    return rendererString;
}

bool glViewWidget::loadGroundTexture(QString fileName)
{
    QImage img(fileName);
    if(img.isNull())
    {
        return false;
    }
    // uploaded on the next frame
    pendingGroundTexture = img;
    update();
    return true;
}

void glViewWidget::setBackgroundColor(QColor _background)
{
    clearColor = _background;
}

/* ---------------------------------------------------------------------------
 *  Input
 * ------------------------------------------------------------------------ */

void glViewWidget::mousePressEvent(QMouseEvent *event)
{
	if(event->button() == Qt::RightButton)
	{
		moveMode = !moveMode;
	}
	else
	{
		return;
	}
	if(moveMode)
	{
        setCursor(QCursor(Qt::BlankCursor));
        mousePos = this->cursor().pos();
		if(this->mapFromGlobal(mousePos).x() < 80)
		{
			mousePos.setX(this->mapToGlobal(QPoint(80, this->mapFromGlobal(mousePos).y())).x());
		}
		else if(this->mapFromGlobal(mousePos).x() > this->width()-80)
		{
			mousePos.setX(this->mapToGlobal(QPoint(this->width()-80, this->mapFromGlobal(mousePos).y())).x());
		}
		if(this->mapFromGlobal(mousePos).y() < 80)
		{
			mousePos.setY(this->mapToGlobal(QPoint(this->mapFromGlobal(mousePos).x(), 80)).y());
		}
		else if(this->mapFromGlobal(mousePos).y() > this->height()-80)
		{
			mousePos.setY(this->mapToGlobal(QPoint(this->mapFromGlobal(mousePos).x(), this->height()-80)).y());
		}
		this->cursor().setPos(mousePos);

		this->setFocus();
		this->grabKeyboard();
		hasChanged = true;
	}
	else
	{
		setCursor(QCursor(Qt::ArrowCursor));
		this->cursor().setPos(mousePos);
		cameraMov = glm::vec4(0.f, 0.f, 0.f, 0.f);

		this->releaseKeyboard();
	}
}

void glViewWidget::mouseMoveEvent(QMouseEvent *event)
{
    Q_UNUSED(event);
}

void glViewWidget::keyPressEvent(QKeyEvent *event)
{
	if(!moveMode) return;

	switch(event->key()) {
	case Qt::Key_W:
		cameraMov.x = 1.f;
		break;
	case Qt::Key_A:
		cameraMov.y = 1.f;
		break;
	case Qt::Key_S:
		cameraMov.z = 1.f;
		break;
	case Qt::Key_D:
		cameraMov.w = 1.f;
		break;
	case Qt::Key_Shift:
		cameraBoost = 2.0f;
		break;
	case Qt::Key_Control:
		cameraBoost = 0.5f;
		break;
	case Qt::Key_Escape:
		break;
	case Qt::Key_Space:
		if(!gloParent->curTrack()) break;
		if(!gloParent->curTrack()->lSections.size())
			povMode = true;
		povMode = !povMode;
		if(!povMode) gloParent->mGraphWidget->drawGraph(10); // 10 = povPos
		break;
	default:
		event->ignore();
		break;
	}
	event->accept();
}

void glViewWidget::keyReleaseEvent(QKeyEvent *event)
{
	if(!moveMode) return;


	switch(event->key()) {
	case Qt::Key_W:
		cameraMov.x = 0.f;
		break;
	case Qt::Key_A:
		cameraMov.y = 0.f;
		break;
	case Qt::Key_S:
		cameraMov.z = 0.f;
		break;
	case Qt::Key_D:
		cameraMov.w = 0.f;
		break;
	case Qt::Key_Shift:
		cameraBoost = 1.0f;
		break;
	case Qt::Key_Control:
		cameraBoost = 1.0f;
		break;
	case Qt::Key_Escape:
		break;
	case Qt::Key_F:
		if(gloParent->isFullScreen()) {
			gloParent->showAll();
			gloParent->showNormal();
		} else {
			gloParent->hideAll();
			gloParent->showFullScreen();
		}
		break;
	case Qt::Key_B:
		drawBorder = 1-drawBorder;
		break;
	case Qt::Key_Left:
		if(povMode)
		{
			gloParent->curTrack()->povPos.x -= cameraBoost*0.1;
		}
		break;
	case Qt::Key_Right:
		if(povMode)
		{
			gloParent->curTrack()->povPos.x += cameraBoost*0.1;
		}
		break;
	case Qt::Key_Down:
		if(povMode)
		{
			gloParent->curTrack()->povPos.y -= cameraBoost*0.1;
		}
		break;
	case Qt::Key_Up:
		if(povMode)
		{
			gloParent->curTrack()->povPos.y += cameraBoost*0.1;
		}
		break;
	default:
		event->ignore();
		break;
	}
	event->accept();
}

void glViewWidget::wheelEvent(QWheelEvent *event)
{
	if(!moveMode) return;
	cameraJump -= event->angleDelta().y();
}

/* ---------------------------------------------------------------------------
 *  Camera
 * ------------------------------------------------------------------------ */

void glViewWidget::setCamera(const glm::vec3 &pos, const glm::vec3 &target)
{
    povMode = false;
    freeFlyPos = pos;
    freeFlyDir = glm::normalize(target - pos);
    freeFlySide = glm::normalize(glm::cross(freeFlyDir, glm::vec3(0.f, 1.f, 0.f)));
}

void glViewWidget::frameAllTracks()
{
    glm::vec3 lo(1e9f), hi(-1e9f);
    bool any = false;
    for(trackHandler* handler : gloParent->getTrackList())
    {
        track* t = handler->trackData;
        const glm::mat4 anchor = anchorFor(t);
        const int count = t->getNumPoints();
        const int step = std::max(1, count/400);
        for(int i = 0; i <= count; i += step)
        {
            const glm::vec3 p = glm::vec3(anchor * glm::vec4(t->getPoint(i)->vPos, 1.f));
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
            any = true;
        }
    }
    if(!any) return;
    const glm::vec3 center = 0.5f*(lo + hi);
    const float extent = std::max(10.f, glm::length(hi - lo));    setCamera(center + glm::vec3(0.45f, 0.35f, 0.55f)*extent, center);
}

void glViewWidget::moveCamera()
{
	if(povMode)
	{
		povPos += (int)(F_HZ*renderTime)*cameraBoost*(cameraMov.x - cameraMov.z);
		if(gloParent->curTrack())
		{
			if(povPos < 0)
			{
				povPos += gloParent->curTrack()->getNumPoints();
			}
			if(povPos > gloParent->curTrack()->getNumPoints())
			{
				povPos = 0;
			}
			povNode = gloParent->curTrack()->getPoint(povPos);
			if(povNode != NULL)
			{
				gloParent->mGraphWidget->drawGraph(10); // 10 = povPos
			}
			else    // should not be possible right now
			{
				povMode = false;
			}
		}
		else
		{
			povMode = false;
		}
	}

	if(moveMode) {
		float rotateX = 0.25f * (mousePos.x() - cursor().pos().x());
		float rotateY = 0.25f * (mousePos.y() - cursor().pos().y());
		float sign = 1.f;
		glm::vec3 up = glm::cross(freeFlySide, freeFlyDir);
		if(up.y < 0)
		{
			sign = -1.f;
		}
		if(!povMode)
		{
			freeFlyDir = glm::angleAxis(TO_RAD(rotateX), sign*glm::vec3(0, 1, 0))*freeFlyDir;
			freeFlySide = glm::angleAxis(TO_RAD(rotateX), sign*glm::vec3(0, 1, 0))*freeFlySide;
			freeFlyDir = glm::angleAxis(TO_RAD(rotateY), freeFlySide)*freeFlyDir;
		}
		this->cursor().setPos(mousePos);
	}

	if(!povMode)
	{
		freeFlyPos += 0.3f*cameraBoost*(cameraMov.x - cameraMov.z)*freeFlyDir - 0.3f*cameraBoost*(cameraMov.y - cameraMov.w)*glm::normalize(glm::cross(freeFlyDir, glm::vec3(0.f, 1.f, 0.f)));
		freeFlyPos += 0.01f*cameraJump * cameraBoost * glm::cross(freeFlyDir, glm::normalize(glm::cross(freeFlyDir, glm::vec3(0.f, 1.f, 0.f))));
	}
	cameraJump = 0;
}

void glViewWidget::buildMatrices(float offset)
{
	float side = tan(fov*F_PI/360.)*(FNEAR);
	glm::mat4 anchorBase;

	// clipSpaceCorr maps OpenGL clip space to the backend's (Vulkan: y down, depth 0..1)
	ProjectionMatrix = clipSpaceCorr * glm::frustum(-side, side, -(float)viewPortHeight/viewPortWidth*side, (float)viewPortHeight/viewPortWidth*side, FNEAR, FFAR);

	if(povMode)
	{
		anchorBase = glm::translate(gloParent->curTrack()->startPos) * glm::rotate(TO_RAD(gloParent->curTrack()->startYaw-90.f), glm::vec3(0.f, 1.f, 0.f));
		glm::vec3 pos = povNode->vRelPos(gloParent->curTrack()->povPos.y, gloParent->curTrack()->povPos.x);
		glm::vec3 direction = povNode->vDirHeart(gloParent->curTrack()->fHeart);
		glm::vec3 side = povNode->vLatHeart(gloParent->curTrack()->fHeart);
		glm::vec3 down = glm::cross(direction, side);

		ModelMatrix = glm::lookAt(glm::vec3(anchorBase * glm::vec4(pos, 1.f)), glm::vec3(anchorBase * glm::vec4(pos+direction, 1.f)), -glm::vec3(anchorBase * glm::vec4(down, 0.f)));
		cameraPos = glm::vec3(anchorBase * glm::vec4(pos, 1.f));
		cameraDir = glm::vec3(anchorBase * glm::vec4(povNode->vDirHeart(gloParent->curTrack()->fHeart), 0.f));
	}
	else
	{
		cameraPos = freeFlyPos;
		glm::vec3 pos = cameraPos + offset*freeFlySide;

		ModelMatrix = glm::lookAt(pos, pos+freeFlyDir, glm::cross(freeFlySide, freeFlyDir));
	}

	ProjectionModelMatrix = ProjectionMatrix*ModelMatrix;
}

void glViewWidget::updateLoD()
{
	static int curTrack = 0;
	QList<trackHandler*> trackList = gloParent->getTrackList();
	if(trackList.isEmpty()) return;
	if(curTrack >= trackList.size()) curTrack = 0;

	curTrack = (curTrack+1)%trackList.size();
	trackList[curTrack]->mMesh->createIndices();
	return;
}
