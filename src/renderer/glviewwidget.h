#ifndef GLVIEWWIDGET_H
#define GLVIEWWIDGET_H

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

#*/

// The 3D view. Rendering goes through Qt's RHI with the Vulkan backend
// (QRhiWidget, Qt 6.7+). The class keeps its old name so the rest of the
// application does not need to change.

#include <QtCore>
#include <QRhiWidget>
#include <rhi/qrhi.h>
#include <QElapsedTimer>
#include <QImage>

#include <glm/glm.hpp>
#include "track.h"

class trackMesh;
class MainWindow;

// One std140 uniform block shared by every shader (binding 0, see shaders/*).
// Each draw gets its own slot in a per-frame dynamic uniform buffer.
struct SceneUniforms
{
    glm::mat4 projectionMatrix;
    glm::mat4 modelMatrix;
    glm::mat4 anchorBase;
    glm::vec4 eyePos;
    glm::vec4 lightDir;
    glm::vec4 defaultColor;
    glm::vec4 sectionColor;
    glm::vec4 transitionColor;
    glm::vec4 cornerTL;
    glm::vec4 cornerTR;
    glm::vec4 cornerBL;
    glm::vec4 cornerBR;
    glm::vec4 params;   // x: floor opacity, y: sun shadow depth bias, z: 1/width, w: 1/height
    glm::ivec4 flags;   // x: color mode, y: floor border, z: floor grid, w: style uses asset color
    glm::vec4 styleShape;   // custom styles: xy scale, zw lateral/normal offset
    glm::vec4 styleParams;  // x: model min z, y: heartline, z: track length, w: smooth along spline
    glm::vec4 styleColor;   // rgb: asset color, a: opacity (also used by track.frag)
    glm::mat4 sunMatrix;    // world -> sun shadow map clip space
    glm::vec4 sunParams;    // x: pass (0 lit, 1 sun depth, 2 ground shadow), y: track shadows, z: map texel (uv), w: map texel (m)
};
static_assert(sizeof(SceneUniforms) == 4*64 + 15*16,"SceneUniforms must match the std140 block in the shaders");

class glViewWidget : public QRhiWidget
{
    Q_OBJECT
public:
    explicit glViewWidget(QWidget *parent = nullptr);
    ~glViewWidget() override;

    QString getRendererString();
    bool loadGroundTexture(QString fileName);

    void setBackgroundColor(QColor _background);

    // Free camera placement (used by the --grab developer option).
    void setCamera(const glm::vec3 &pos, const glm::vec3 &target);
    void frameAllTracks();      // look at all tracks from above and to the side

    int curTrackShader;
    bool povMode;
    mnode* povNode;
    bool paintMode;
    bool moveMode;
    int povPos;
    glm::vec4 cameraMov;
    double mSec;
    bool hasChanged;
    glm::vec3 cameraPos;

protected:
    void initialize(QRhiCommandBuffer *cb) override;
    void render(QRhiCommandBuffer *cb) override;
    void releaseResources() override;

    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    // Shadows: the floor shadow is everything above the floor flattened onto
    // it in screen space (ProgSimpleSM/ProgStyleGround into TargetShadow).
    // From "medium" up, track parts also shadow each other through a sun
    // shadow map (ProgSunDepth/ProgStyleSun into TargetSun), sampled by track.frag.
    enum Program { ProgTrack, ProgFloor, ProgSky, ProgNormals, ProgOcclusion, ProgSimpleSM, ProgSunDepth,
                   ProgStyle, ProgStyleNormals, ProgStyleSun, ProgStyleGround, ProgCount };
    enum Target { TargetMain, TargetShadow, TargetNormal, TargetOcclusion, TargetSun };
    enum VertexFormat { FmtTrack, FmtFloor, FmtQuad, FmtStyle };
    enum PipelineState { StateDefault, StateNoDepth, StateTransparent };

    struct DrawCmd
    {
        QRhiGraphicsPipeline *pipeline;
        QRhiShaderResourceBindings *srb;
        quint32 uniformOffset;
        QRhiBuffer *vbuf;
        QRhiBuffer *ibuf;   // null for non-indexed draws
        quint32 count;
        quint32 first;
        QRhiBuffer *instanceBuf;    // per-instance vertex buffer, or null
        quint32 instanceOffset;
        quint32 instanceCount;
        trackMesh *styleMesh;       // bindings resolved at record time (styleSrbFor)
        bool styleShadowPass;       // use the style bindings without textures
    };
    typedef QVector<DrawCmd> DrawList;

    // setup
    void createResources();
    void releaseAll();
    void resizeOffscreenTargets(const QSize &size);
    void rebuildShaderResourceBindings();
    void createStaticMeshes(QRhiResourceUpdateBatch *u);
    void createTextures(QRhiResourceUpdateBatch *u);
    void applyPendingGroundTexture(QRhiResourceUpdateBatch *u);
    QRhiTexture *textureFromImage(const QImage &image, QRhiResourceUpdateBatch *u);
    QRhiTexture *cubeTextureFromFiles(const char *negx, const char *negy, const char *negz,
                                      const char *posx, const char *posy, const char *posz,
                                      QRhiResourceUpdateBatch *u);
    QRhiGraphicsPipeline *pipeline(Program prog, QRhiGraphicsPipeline::Topology topology,
                                   VertexFormat format, Target target, PipelineState state = StateDefault);
    QRhiShaderResourceBindings *srbFor(Program prog);
    void uploadMesh(trackMesh *mesh, QRhiResourceUpdateBatch *u);

    // per frame
    quint32 allocUniforms(const SceneUniforms &uniforms);
    SceneUniforms baseUniforms() const;
    glm::mat4 anchorFor(track *myTrack) const;
    void computeCorners(SceneUniforms &uniforms) const;
    void addDraw(DrawList &list, QRhiGraphicsPipeline *ps, Program prog, quint32 uniformOffset,
                 QRhiBuffer *vbuf, quint32 count, QRhiBuffer *ibuf = nullptr, quint32 first = 0);
    void addTrackGeometry(DrawList &list, trackMesh *mesh, Program prog, Target target,
                          PipelineState state, quint32 offset, quint32 supportOffset, bool rails = true);
    void prepareTrack(DrawList &list, trackHandler *_track, bool toNormalMap);
    void prepareStyle(DrawList &list, trackHandler *_track, const SceneUniforms &base, bool toNormalMap);
    void uploadStyleModels(trackMesh *mesh, QRhiResourceUpdateBatch *u);
    QRhiShaderResourceBindings *styleSrbFor(trackMesh *mesh, bool shadowPass);
    QVector<QRhiShaderResourceBinding> styleBindings(QRhiBuffer *spline, bool shadowPass) const;
    void prepareStyleShadow(DrawList &list, trackHandler *_track, const SceneUniforms &base, Program prog, Target target);
    void prepareGroundShadow(DrawList &list, trackHandler *_track);
    void prepareSunShadow(DrawList &list, trackHandler *_track);
    bool updateSunMatrix();
    void prepareOcclusion(DrawList &normalList, DrawList &occlusionList);
    void prepareFloor(DrawList &list);
    void prepareSky(DrawList &list);
    void recordPass(QRhiCommandBuffer *cb, QRhiRenderTarget *rt, const QColor &clear,
                    const DrawList &list, QRhiResourceUpdateBatch *u);

    void moveCamera();
    void buildMatrices(float offset);
    void updateLoD();

    QPoint mousePos;

    glm::vec3 freeFlyPos;
    glm::vec3 freeFlyDir;
    glm::vec3 freeFlySide;
    glm::vec3 cameraDir;

    int cameraJump;
    float cameraBoost;
    QColor clearColor;

    glm::mat4x4 ProjectionModelMatrix;
    glm::mat4x4 ModelMatrix;
    glm::mat4x4 ProjectionMatrix;
    glm::mat4x4 clipSpaceCorr;

    int drawBorder;

    int viewPortWidth, viewPortHeight;

    QElapsedTimer frameTimer;
    float renderTime;
    float fov;

    int shadowMode;
    float floorOpacity;
    bool initialized;
    bool ready;

    glm::vec3 lightDir;
    glm::mat4 sunMatrix;
    glm::vec4 sunParams;    // see SceneUniforms
    float sunBias;

    QString rendererString;
    QImage pendingGroundTexture;

    // RHI resources (owned)
    QRhi *m_rhi;
    QShader m_vs[ProgCount];
    QShader m_fs[ProgCount];

    QRhiBuffer *m_ubuf;
    QByteArray m_uniformData;
    quint32 m_uniformSlotSize;

    QRhiBuffer *m_floorVbuf;
    QRhiBuffer *m_quadVbuf;

    QRhiTexture *m_rasterTexture;
    QRhiTexture *m_floorTexture;
    QRhiTexture *m_metalTexture;
    QRhiTexture *m_skyTexture;

    QRhiSampler *m_nearestClamp;
    QRhiSampler *m_linearRepeat;
    QRhiSampler *m_linearMirror;
    QRhiSampler *m_cubeSampler;

    QSize m_offscreenSize;
    QRhiTexture *m_sunTex;             // sun shadow map (depth seen from the sun)
    QRhiRenderBuffer *m_sunDs;
    QRhiTextureRenderTarget *m_sunRt;
    QRhiRenderPassDescriptor *m_sunRp;
    bool m_sunReady;                   // cleared at least once (track.frag always binds it)
    QRhiTexture *m_shadowTex;          // floor shadow in screen space (1 lit, 0 shadow)
    QRhiRenderBuffer *m_shadowDs;
    QRhiTextureRenderTarget *m_shadowRt;
    QRhiRenderPassDescriptor *m_shadowRp;
    QRhiTexture *m_normalTex;
    QRhiRenderBuffer *m_normalDs;
    QRhiTextureRenderTarget *m_normalRt;
    QRhiRenderPassDescriptor *m_normalRp;
    QRhiTexture *m_occlusionTex;
    QRhiTextureRenderTarget *m_occlusionRt;
    QRhiRenderPassDescriptor *m_occlusionRp;

    QRhiShaderResourceBindings *m_srbPlain;
    QRhiShaderResourceBindings *m_srbTrack;
    QRhiShaderResourceBindings *m_srbFloor;
    QRhiShaderResourceBindings *m_srbSky;
    QRhiShaderResourceBindings *m_srbOcclusion;
    QRhiShaderResourceBindings *m_srbStyleLayout;   // layout template for per-track style bindings
    QRhiShaderResourceBindings *m_srbStyleShadowLayout;
    QRhiBuffer *m_styleDummyBuf;
    quint32 m_srbGeneration;                        // bumped when shared bindings change
    QHash<const void*, QRhiBuffer*> m_styleModelBufs;
    DrawList m_transparentList;                     // drawn after the floor and sky

    QHash<quint32, QRhiGraphicsPipeline*> m_pipelines;
};

#endif // GLVIEWWIDGET_H
