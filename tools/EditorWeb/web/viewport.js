// Rendu du viewport sur la carte graphique (WebGL).
//
// Le moteur C++ reste seul maître de la scène : ce fichier ne fait que dessiner
// l'état qu'il reçoit et renvoyer les gestes de l'utilisateur. Avantages : le
// viewport est fluide (des centaines de milliers de pixels par image au lieu
// d'un PNG renvoyé par le serveur), et il profite des ombres, des lumières et
// des textures. Si WebGL n'est pas disponible, l'éditeur retombe sur le rendu
// serveur (voir app.js) plutôt que d'afficher un écran noir.
(function (global) {
  'use strict';

  const M = global.ViewMath;

  // --- shaders ----------------------------------------------------------
  const MAIN_VS = `
    attribute vec3 aPos;
    attribute vec3 aNormal;
    attribute vec2 aUv;
    uniform mat4 uViewProj;
    uniform mat4 uModel;
    uniform mat3 uNormalMat;
    varying vec3 vWorld;
    varying vec3 vNormal;
    varying vec2 vUv;
    void main() {
      vec4 world = uModel * vec4(aPos, 1.0);
      vWorld = world.xyz;
      vNormal = normalize(uNormalMat * aNormal);
      vUv = aUv;
      gl_Position = uViewProj * world;
    }`;

  const MAIN_FS = `
    precision mediump float;
    varying vec3 vWorld;
    varying vec3 vNormal;
    varying vec2 vUv;

    uniform vec3 uCamPos;
    uniform vec3 uBaseColor;
    uniform vec3 uEmission;
    uniform float uRoughness;
    uniform float uMetallic;
    uniform int uTextureMode;

    uniform vec3 uSunDir;
    uniform vec3 uSunColor;
    uniform vec3 uAmbient;

    uniform vec3 uPointPos[8];
    uniform vec3 uPointColor[8];
    uniform float uPointRange[8];
    uniform int uPointCount;

    uniform mat4 uLightVP;
    uniform sampler2D uShadowMap;
    uniform float uShadowTexel;
    uniform float uShadowStrength;

    uniform vec3 uFogColor;
    uniform float uFogDensity;

    // Texture procédurale : aucune image à charger, donc rien à installer et
    // aucun chemin de fichier à casser.
    vec3 procedural(vec2 uv, int mode) {
      if (mode == 1) {                       // damier
        float c = mod(floor(uv.x * 8.0) + floor(uv.y * 8.0), 2.0);
        return mix(vec3(0.92), vec3(0.62), c);
      } else if (mode == 2) {                // briques
        float row = floor(uv.y * 10.0);
        float offset = mod(row, 2.0) * 0.5;
        float bx = fract(uv.x * 5.0 + offset);
        float by = fract(uv.y * 10.0);
        float mortar = step(bx, 0.06) + step(by, 0.08);
        return mix(vec3(0.62, 0.31, 0.24), vec3(0.35, 0.33, 0.31), clamp(mortar, 0.0, 1.0));
      } else if (mode == 3) {                // grille technique
        vec2 g = abs(fract(uv * 12.0) - 0.5);
        float line = smoothstep(0.46, 0.5, max(g.x, g.y));
        return mix(vec3(0.16, 0.18, 0.22), vec3(0.45, 0.55, 0.75), line);
      } else if (mode == 4) {                // bois
        float rings = sin(uv.y * 40.0 + sin(uv.x * 6.0) * 2.0) * 0.5 + 0.5;
        return mix(vec3(0.42, 0.26, 0.13), vec3(0.60, 0.40, 0.22), rings);
      }
      return vec3(1.0);
    }

    float unpackDepth(vec4 rgba) {
      return rgba.r + rgba.g / 255.0 + rgba.b / 65025.0 + rgba.a / 16581375.0;
    }

    float shadowFactor() {
      if (uShadowStrength <= 0.0) return 1.0;
      vec4 lightSpace = uLightVP * vec4(vWorld, 1.0);
      vec3 proj = lightSpace.xyz / lightSpace.w;
      proj = proj * 0.5 + 0.5;
      if (proj.x < 0.001 || proj.x > 0.999 || proj.y < 0.001 || proj.y > 0.999 || proj.z > 1.0) {
        return 1.0;
      }
      float bias = 0.0018;
      float shadowed = 0.0;
      // 4 prélèvements : le PCF 3x3 complet coûte cher sur un rasteriseur
      // logiciel de secours (certains navigateurs n'ont pas de GPU).
      shadowed += step(unpackDepth(texture2D(uShadowMap, proj.xy + vec2(-uShadowTexel, -uShadowTexel))), proj.z - bias);
      shadowed += step(unpackDepth(texture2D(uShadowMap, proj.xy + vec2( uShadowTexel, -uShadowTexel))), proj.z - bias);
      shadowed += step(unpackDepth(texture2D(uShadowMap, proj.xy + vec2(-uShadowTexel,  uShadowTexel))), proj.z - bias);
      shadowed += step(unpackDepth(texture2D(uShadowMap, proj.xy + vec2( uShadowTexel,  uShadowTexel))), proj.z - bias);
      return 1.0 - (shadowed / 4.0) * uShadowStrength;
    }

    void main() {
      vec3 N = normalize(vNormal);
      vec3 V = normalize(uCamPos - vWorld);
      vec3 albedo = uBaseColor;
      if (uTextureMode > 0) albedo *= procedural(vUv, uTextureMode);

      float shadow = shadowFactor();

      // Soleil (lumière directionnelle) + spéculaire Blinn-Phong.
      vec3 L = normalize(-uSunDir);
      float ndl = max(dot(N, L), 0.0);
      float shininess = mix(4.0, 128.0, 1.0 - uRoughness);
      vec3 H = normalize(L + V);
      float spec = pow(max(dot(N, H), 0.0), shininess) * mix(0.04, 1.0, uMetallic);
      vec3 color = albedo * (uAmbient + uSunColor * ndl * shadow);
      color += uSunColor * spec * shadow * 0.6;

      // Lumières ponctuelles.
      for (int i = 0; i < 8; ++i) {
        if (i >= uPointCount) break;
        vec3 d = uPointPos[i] - vWorld;
        float dist = length(d);
        if (dist > uPointRange[i]) continue;
        vec3 Lp = d / max(dist, 0.0001);
        float atten = clamp(1.0 - dist / uPointRange[i], 0.0, 1.0);
        atten *= atten;
        float ndlp = max(dot(N, Lp), 0.0);
        vec3 Hp = normalize(Lp + V);
        float specp = pow(max(dot(N, Hp), 0.0), shininess) * mix(0.04, 1.0, uMetallic);
        color += uPointColor[i] * atten * (albedo * ndlp + specp * 0.4);
      }

      color += uEmission;

      // Brouillard : donne de la profondeur sans coût de post-traitement.
      float dist = length(uCamPos - vWorld);
      float fog = clamp(1.0 - exp(-dist * uFogDensity), 0.0, 1.0);
      color = mix(color, uFogColor, fog);
      gl_FragColor = vec4(color, 1.0);
    }`;

  const FLAT_VS = `
    attribute vec3 aPos;
    attribute vec4 aColor;
    uniform mat4 uViewProj;
    uniform mat4 uModel;
    varying vec4 vColor;
    void main() {
      vColor = aColor;
      gl_Position = uViewProj * uModel * vec4(aPos, 1.0);
    }`;

  const FLAT_FS = `
    precision mediump float;
    varying vec4 vColor;
    uniform float uAlpha;
    void main() { gl_FragColor = vec4(vColor.rgb, vColor.a * uAlpha); }`;

  const DEPTH_VS = `
    attribute vec3 aPos;
    uniform mat4 uModel;
    uniform mat4 uLightVP;
    varying float vDepth;
    void main() {
      vec4 clip = uLightVP * uModel * vec4(aPos, 1.0);
      vDepth = clip.z / clip.w;
      gl_Position = clip;
    }`;

  // La profondeur est encodée dans les 4 canaux : compatible partout, sans
  // dépendre de WEBGL_depth_texture.
  const DEPTH_FS = `
    precision mediump float;
    varying float vDepth;
    vec4 packDepth(float d) {
      vec4 enc = vec4(1.0, 255.0, 65025.0, 16581375.0) * d;
      enc = fract(enc);
      enc -= enc.yzww * vec4(1.0 / 255.0, 1.0 / 255.0, 1.0 / 255.0, 0.0);
      return enc;
    }
    void main() { gl_FragColor = packDepth(clamp(vDepth * 0.5 + 0.5, 0.0, 1.0)); }`;

  const SKY_VS = `
    attribute vec2 aPos;
    varying vec2 vUv;
    void main() { vUv = aPos * 0.5 + 0.5; gl_Position = vec4(aPos, 0.999, 1.0); }`;

  const SKY_FS = `
    precision mediump float;
    varying vec2 vUv;
    uniform vec3 uTop;
    uniform vec3 uBottom;
    void main() {
      float t = smoothstep(0.0, 1.0, vUv.y);
      gl_FragColor = vec4(mix(uBottom, uTop, t), 1.0);
    }`;

  const TEXTURE_MODES = { '': 0, damier: 1, briques: 2, grille: 3, bois: 4 };

  function compile(gl, type, source) {
    const shader = gl.createShader(type);
    gl.shaderSource(shader, source);
    gl.compileShader(shader);
    if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS)) {
      throw new Error('shader : ' + gl.getShaderInfoLog(shader));
    }
    return shader;
  }

  function program(gl, vs, fs) {
    const p = gl.createProgram();
    gl.attachShader(p, compile(gl, gl.VERTEX_SHADER, vs));
    gl.attachShader(p, compile(gl, gl.FRAGMENT_SHADER, fs));
    gl.linkProgram(p);
    if (!gl.getProgramParameter(p, gl.LINK_STATUS)) {
      throw new Error('programme : ' + gl.getProgramInfoLog(p));
    }
    return p;
  }

  // --- géométrie --------------------------------------------------------
  function buffer(gl, mesh) {
    const vbo = gl.createBuffer();
    // position(3) + normale(3) + uv(2)
    const data = new Float32Array(mesh.vertices.length * 8);
    for (let i = 0; i < mesh.vertices.length; ++i) {
      const v = mesh.vertices[i];
      data.set([v.p[0], v.p[1], v.p[2], v.n[0], v.n[1], v.n[2], v.u[0], v.u[1]], i * 8);
    }
    gl.bindBuffer(gl.ARRAY_BUFFER, vbo);
    gl.bufferData(gl.ARRAY_BUFFER, data, gl.STATIC_DRAW);
    const ibo = gl.createBuffer();
    gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, ibo);
    gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, new Uint16Array(mesh.indices), gl.STATIC_DRAW);
    return { vbo, ibo, count: mesh.indices.length };
  }

  function cubeMesh() {
    const faces = [
      { n: [0, 0, 1], v: [[-0.5, -0.5, 0.5], [0.5, -0.5, 0.5], [0.5, 0.5, 0.5], [-0.5, 0.5, 0.5]] },
      { n: [0, 0, -1], v: [[0.5, -0.5, -0.5], [-0.5, -0.5, -0.5], [-0.5, 0.5, -0.5], [0.5, 0.5, -0.5]] },
      { n: [1, 0, 0], v: [[0.5, -0.5, 0.5], [0.5, -0.5, -0.5], [0.5, 0.5, -0.5], [0.5, 0.5, 0.5]] },
      { n: [-1, 0, 0], v: [[-0.5, -0.5, -0.5], [-0.5, -0.5, 0.5], [-0.5, 0.5, 0.5], [-0.5, 0.5, -0.5]] },
      { n: [0, 1, 0], v: [[-0.5, 0.5, 0.5], [0.5, 0.5, 0.5], [0.5, 0.5, -0.5], [-0.5, 0.5, -0.5]] },
      { n: [0, -1, 0], v: [[-0.5, -0.5, -0.5], [0.5, -0.5, -0.5], [0.5, -0.5, 0.5], [-0.5, -0.5, 0.5]] },
    ];
    const vertices = [];
    const indices = [];
    const uvs = [[0, 0], [1, 0], [1, 1], [0, 1]];
    faces.forEach((face, f) => {
      face.v.forEach((p, i) => {
        vertices.push({ p, n: face.n, u: uvs[i] });
      });
      const b = f * 4;
      indices.push(b, b + 1, b + 2, b, b + 2, b + 3);
    });
    return { vertices, indices };
  }

  function sphereMesh(segments = 24, rings = 16) {
    const vertices = [];
    const indices = [];
    for (let r = 0; r <= rings; ++r) {
      const v = r / rings;
      const phi = v * Math.PI;
      for (let s = 0; s <= segments; ++s) {
        const u = s / segments;
        const theta = u * Math.PI * 2;
        const x = Math.sin(phi) * Math.cos(theta) * 0.5;
        const y = Math.cos(phi) * 0.5;
        const z = Math.sin(phi) * Math.sin(theta) * 0.5;
        const nx = Math.sin(phi) * Math.cos(theta);
        const ny = Math.cos(phi);
        const nz = Math.sin(phi) * Math.sin(theta);
        vertices.push({ p: [x, y, z], n: [nx, ny, nz], u: [u, 1 - v] });
      }
    }
    for (let r = 0; r < rings; ++r) {
      for (let s = 0; s < segments; ++s) {
        const a = r * (segments + 1) + s;
        const b = a + segments + 1;
        indices.push(a, b, a + 1, a + 1, b, b + 1);
      }
    }
    return { vertices, indices };
  }

  function planeMesh() {
    return {
      vertices: [
        { p: [-0.5, 0, -0.5], n: [0, 1, 0], u: [0, 0] },
        { p: [0.5, 0, -0.5], n: [0, 1, 0], u: [1, 0] },
        { p: [0.5, 0, 0.5], n: [0, 1, 0], u: [1, 1] },
        { p: [-0.5, 0, 0.5], n: [0, 1, 0], u: [0, 1] },
      ],
      indices: [0, 1, 2, 0, 2, 3],
    };
  }

  function cylinderMesh(segments = 24, top = 0.5, bottom = 0.5) {
    const vertices = [];
    const indices = [];
    for (let s = 0; s <= segments; ++s) {
      const theta = (s / segments) * Math.PI * 2;
      const cx = Math.cos(theta), sz = Math.sin(theta);
      vertices.push({ p: [cx * bottom, -0.5, sz * bottom], n: [cx, 0, sz], u: [s / segments, 0] });
      vertices.push({ p: [cx * top, 0.5, sz * top], n: [cx, 0, sz], u: [s / segments, 1] });
    }
    for (let s = 0; s < segments; ++s) {
      const a = s * 2;
      indices.push(a, a + 2, a + 1, a + 1, a + 2, a + 3);
    }
    // Disques haut et bas (pour que la forme soit fermée)
    const capStart = vertices.length;
    vertices.push({ p: [0, 0.5, 0], n: [0, 1, 0], u: [0.5, 0.5] });
    vertices.push({ p: [0, -0.5, 0], n: [0, -1, 0], u: [0.5, 0.5] });
    for (let s = 0; s <= segments; ++s) {
      const theta = (s / segments) * Math.PI * 2;
      const cx = Math.cos(theta), sz = Math.sin(theta);
      vertices.push({ p: [cx * top, 0.5, sz * top], n: [0, 1, 0], u: [cx * 0.5 + 0.5, sz * 0.5 + 0.5] });
      vertices.push({ p: [cx * bottom, -0.5, sz * bottom], n: [0, -1, 0], u: [cx * 0.5 + 0.5, sz * 0.5 + 0.5] });
    }
    for (let s = 0; s < segments; ++s) {
      const t = capStart + 2 + s * 2;
      indices.push(capStart, t, t + 2);
      indices.push(capStart + 1, t + 3, t + 1);
    }
    return { vertices, indices };
  }

  // --- Viewport ---------------------------------------------------------
  class Viewport {
    constructor(canvas) {
      this.canvas = canvas;
      this.gl = canvas.getContext('webgl', { antialias: true, alpha: false, preserveDrawingBuffer: false })
             || canvas.getContext('experimental-webgl');
      if (!this.gl) throw new Error('WebGL indisponible');
      this.entities = [];
      this.selected = 0;
      this.tool = 'select';
      this.showGrid = true;
      this.shadows = true;
      this.camera = { target: M.v3(0, 1, 0), yaw: 35, pitch: 22, distance: 14 };
      this.handlers = { pick: null, transform: null, select: null, dragend: null };
      this.drag = null;
      this.shadowSize = 1024;
      this._initGL();
      this._initSceneBuffers();
      this._bindInput();
      this.resize();
    }

    on(name, fn) { this.handlers[name] = fn; return this; }

    _initGL() {
      const gl = this.gl;
      this.programs = {
        main: program(gl, MAIN_VS, MAIN_FS),
        flat: program(gl, FLAT_VS, FLAT_FS),
        depth: program(gl, DEPTH_VS, DEPTH_FS),
        sky: program(gl, SKY_VS, SKY_FS),
      };
      this.loc = {};
      for (const [name, p] of Object.entries(this.programs)) {
        this.loc[name] = {};
        const count = name === 'main' ? 40 : 8;
        for (let i = 0; i < count; ++i) {
          const active = gl.getProgramParameter(p, gl.ACTIVE_UNIFORMS);
          if (i >= active) break;
          const info = gl.getActiveUniform(p, i);
          if (!info) break;
          this.loc[name][info.name.replace('[0]', '')] = gl.getUniformLocation(p, info.name);
        }
        this.loc[name]._attribs = {};
      }

      // Cible de rendu pour la carte d'ombres.
      this.shadowTex = gl.createTexture();
      gl.bindTexture(gl.TEXTURE_2D, this.shadowTex);
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, this.shadowSize, this.shadowSize, 0, gl.RGBA,
                    gl.UNSIGNED_BYTE, null);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
      this.shadowFbo = gl.createFramebuffer();
      gl.bindFramebuffer(gl.FRAMEBUFFER, this.shadowFbo);
      gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, this.shadowTex, 0);
      this.depthRenderbuffer = gl.createRenderbuffer();
      gl.bindRenderbuffer(gl.RENDERBUFFER, this.depthRenderbuffer);
      gl.renderbufferStorage(gl.RENDERBUFFER, gl.DEPTH_COMPONENT16, this.shadowSize, this.shadowSize);
      gl.framebufferRenderbuffer(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.RENDERBUFFER, this.depthRenderbuffer);
      gl.bindFramebuffer(gl.FRAMEBUFFER, null);

      gl.enable(gl.DEPTH_TEST);
      gl.enable(gl.CULL_FACE);
      gl.cullFace(gl.BACK);
      gl.clearColor(0.08, 0.09, 0.12, 1);
    }

    _initSceneBuffers() {
      const gl = this.gl;
      const mode = TEXTURE_MODES;
      this.textureModes = mode;
      this.meshes = {
        0: buffer(gl, cubeMesh()),
        1: buffer(gl, sphereMesh()),
        2: buffer(gl, planeMesh()),
        3: buffer(gl, cylinderMesh(24, 0.5, 0.5)),
        4: buffer(gl, cylinderMesh(24, 0.0, 0.5)),
      };
      // Grille + axes, en un seul tampon de lignes.
      const lines = [];
      const push = (a, b, c) => {
        lines.push(a[0], a[1], a[2], c[0], c[1], c[2], 1);
        lines.push(b[0], b[1], b[2], c[0], c[1], c[2], 1);
      };
      const half = 20;
      for (let i = -half; i <= half; ++i) {
        const strong = i === 0;
        const color = strong ? [0.32, 0.34, 0.40] : [0.17, 0.18, 0.22];
        push([i, 0, -half], [i, 0, half], color);
        push([-half, 0, i], [half, 0, i], color);
      }
      this.gridBuffer = gl.createBuffer();
      gl.bindBuffer(gl.ARRAY_BUFFER, this.gridBuffer);
      gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(lines), gl.STATIC_DRAW);
      this.gridCount = lines.length / 7;

      // Quad plein écran pour le ciel.
      this.skyBuffer = gl.createBuffer();
      gl.bindBuffer(gl.ARRAY_BUFFER, this.skyBuffer);
      gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 1, -1, -1, 1, 1, 1]), gl.STATIC_DRAW);

      this.gizmoBuffer = gl.createBuffer();
      this.overlayBuffer = gl.createBuffer();
    }

    // --- cycle de vie ---------------------------------------------------
    resize() {
      const rect = this.canvas.getBoundingClientRect();
      const dpr = Math.min(global.devicePixelRatio || 1, 2);
      const w = Math.max(1, Math.round(rect.width * dpr));
      const h = Math.max(1, Math.round(rect.height * dpr));
      if (this.canvas.width !== w || this.canvas.height !== h) {
        this.canvas.width = w;
        this.canvas.height = h;
      }
      this.width = w;
      this.height = h;
    }

    setEntities(entities) { this.entities = entities || []; }
    setSelected(id) { this.selected = id || 0; }
    setTool(tool) { this.tool = tool; }
    setGrid(on) { this.showGrid = on; }
    setShadows(on) { this.shadows = on; }
    getSelected() {
      return this.entities.find((e) => e.id === this.selected) || null;
    }

    // --- caméra ---------------------------------------------------------
    viewMatrix() {
      const eye = M.orbitEye(this.camera.target, this.camera.yaw, this.camera.pitch, this.camera.distance);
      return M.lookAt(eye, this.camera.target, M.v3(0, 1, 0));
    }

    eye() {
      return M.orbitEye(this.camera.target, this.camera.yaw, this.camera.pitch, this.camera.distance);
    }

    focus(id) {
      const e = this.entities.find((x) => x.id === id);
      if (!e) return;
      this.camera.target = M.v3(e.position[0], e.position[1], e.position[2]);
      const scale = Math.max(e.scale[0], e.scale[1], e.scale[2], 0.5);
      this.camera.distance = Math.max(3, scale * 4.5);
    }

    // --- rendu ----------------------------------------------------------
    _attribs(prog, locs, names) {
      const gl = this.gl;
      const out = {};
      for (const name of names) {
        const l = gl.getAttribLocation(prog, name);
        out[name] = l;
      }
      return out;
    }

    _sunLight() {
      const sun = this.entities.find((e) => e.light && e.light.enabled && e.light.type === 0);
      if (!sun) return { dir: M.normalize(M.v3(-0.4, -1, -0.3)), color: [1, 1, 1], intensity: 1 };
      const d = sun.light.direction || [-0.4, -1, -0.3];
      return {
        dir: M.normalize(M.v3(d[0], d[1], d[2])),
        color: sun.light.color,
        intensity: sun.light.intensity,
      };
    }

    _pointLights() {
      return this.entities
        .filter((e) => e.light && e.light.enabled && e.light.type === 1)
        .slice(0, 8)
        .map((e) => ({
          pos: e.position,
          color: e.light.color.map((c) => c * e.light.intensity),
          range: e.light.range || 12,
        }));
    }

    render() {
      const gl = this.gl;
      this.resize();
      const view = this.viewMatrix();
      const proj = M.perspective(60, this.width / this.height, 0.1, 500);
      const viewProj = M.multiply(proj, view);
      const eye = this.eye();
      const sun = this._sunLight();
      const points = this._pointLights();

      // 1. Carte d'ombres (rendue depuis le soleil).
      const lightVP = this._lightViewProj(sun.dir);
      if (this.shadows) this._renderShadowMap(lightVP);

      gl.bindFramebuffer(gl.FRAMEBUFFER, null);
      gl.viewport(0, 0, this.width, this.height);
      gl.clearColor(0.07, 0.08, 0.11, 1);
      gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);

      this._drawSky();
      if (this.showGrid) this._drawGrid(viewProj);
      this._drawMeshes(viewProj, eye, sun, points, lightVP);
      this._drawSelection(viewProj);
      if (this.tool !== 'select' && this.selected) this._drawGizmo(viewProj);
      this.lastFrame = { viewProj, view, proj, eye };
    }

    _lightViewProj(dir) {
      const center = M.v3(0, 1, 0);
      const eye = M.add(center, M.mul(dir, -25));
      const view = M.lookAt(eye, center, M.v3(0, 1, 0));
      const proj = M.ortho(-22, 22, -22, 22, 1, 80);
      return M.multiply(proj, view);
    }

    _renderShadowMap(lightVP) {
      const gl = this.gl;
      gl.bindFramebuffer(gl.FRAMEBUFFER, this.shadowFbo);
      gl.viewport(0, 0, this.shadowSize, this.shadowSize);
      gl.clearColor(1, 1, 1, 1);
      gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
      const p = this.programs.depth;
      gl.useProgram(p);
      gl.uniformMatrix4fv(this.loc.depth.uLightVP, false, lightVP);
      const aPos = gl.getAttribLocation(p, 'aPos');
      for (const e of this.entities) {
        if (!e.mesh || !e.mesh.visible) continue;
        const mesh = this.meshes[e.mesh.primitive] || this.meshes[0];
        const model = M.multiply(
          M.trs(M.v3(e.position[0], e.position[1], e.position[2]),
                M.v3(e.rotation[0], e.rotation[1], e.rotation[2]),
                M.v3(e.scale[0], e.scale[1], e.scale[2])),
          M.identity()
        );
        gl.uniformMatrix4fv(this.loc.depth.uModel, false, model);
        gl.bindBuffer(gl.ARRAY_BUFFER, mesh.vbo);
        gl.enableVertexAttribArray(aPos);
        gl.vertexAttribPointer(aPos, 3, gl.FLOAT, false, 32, 0);
        gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, mesh.ibo);
        gl.drawElements(gl.TRIANGLES, mesh.count, gl.UNSIGNED_SHORT, 0);
      }
      gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    }

    _drawSky() {
      const gl = this.gl;
      const p = this.programs.sky;
      gl.useProgram(p);
      gl.depthMask(false);
      gl.disable(gl.CULL_FACE);
      gl.uniform3f(gl.getUniformLocation(p, 'uTop'), 0.10, 0.13, 0.24);
      gl.uniform3f(gl.getUniformLocation(p, 'uBottom'), 0.30, 0.34, 0.45);
      const a = gl.getAttribLocation(p, 'aPos');
      gl.bindBuffer(gl.ARRAY_BUFFER, this.skyBuffer);
      gl.enableVertexAttribArray(a);
      gl.vertexAttribPointer(a, 2, gl.FLOAT, false, 0, 0);
      gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
      gl.enable(gl.CULL_FACE);
      gl.depthMask(true);
    }

    _flatDraw(data, viewProj, model, alpha, width) {
      const gl = this.gl;
      const p = this.programs.flat;
      gl.useProgram(p);
      gl.uniformMatrix4fv(gl.getUniformLocation(p, 'uViewProj'), false, viewProj);
      gl.uniformMatrix4fv(gl.getUniformLocation(p, 'uModel'), false, model || M.identity());
      gl.uniform1f(gl.getUniformLocation(p, 'uAlpha'), alpha === undefined ? 1 : alpha);
      gl.bindBuffer(gl.ARRAY_BUFFER, this.overlayBuffer);
      gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(data), gl.DYNAMIC_DRAW);
      const aPos = gl.getAttribLocation(p, 'aPos');
      const aColor = gl.getAttribLocation(p, 'aColor');
      gl.enableVertexAttribArray(aPos);
      gl.vertexAttribPointer(aPos, 3, gl.FLOAT, false, 28, 0);
      gl.enableVertexAttribArray(aColor);
      gl.vertexAttribPointer(aColor, 4, gl.FLOAT, false, 28, 12);
      if (width) gl.lineWidth(width);
      gl.drawArrays(gl.LINES, 0, data.length / 7);
    }

    _drawGrid(viewProj) {
      const gl = this.gl;
      const p = this.programs.flat;
      gl.useProgram(p);
      gl.uniformMatrix4fv(gl.getUniformLocation(p, 'uViewProj'), false, viewProj);
      gl.uniformMatrix4fv(gl.getUniformLocation(p, 'uModel'), false, M.identity());
      gl.uniform1f(gl.getUniformLocation(p, 'uAlpha'), 1);
      const aPos = gl.getAttribLocation(p, 'aPos');
      const aColor = gl.getAttribLocation(p, 'aColor');
      gl.bindBuffer(gl.ARRAY_BUFFER, this.gridBuffer);
      gl.enableVertexAttribArray(aPos);
      gl.vertexAttribPointer(aPos, 3, gl.FLOAT, false, 28, 0);
      gl.enableVertexAttribArray(aColor);
      gl.vertexAttribPointer(aColor, 4, gl.FLOAT, false, 28, 12);
      gl.drawArrays(gl.LINES, 0, this.gridCount);
    }

    _drawMeshes(viewProj, eye, sun, points, lightVP) {
      const gl = this.gl;
      const p = this.programs.main;
      gl.useProgram(p);
      const L = this.loc.main;
      gl.uniformMatrix4fv(L.uViewProj, false, viewProj);
      gl.uniform3f(L.uCamPos, eye.x, eye.y, eye.z);
      gl.uniform3f(L.uSunDir, sun.dir.x, sun.dir.y, sun.dir.z);
      gl.uniform3f(L.uSunColor, sun.color[0] * sun.intensity, sun.color[1] * sun.intensity,
                   sun.color[2] * sun.intensity);
      gl.uniform3f(L.uAmbient, 0.22, 0.24, 0.30);
      gl.uniform3f(L.uFogColor, 0.09, 0.10, 0.14);
      gl.uniform1f(L.uFogDensity, 0.012);
      gl.uniformMatrix4fv(L.uLightVP, false, lightVP);
      gl.uniform1f(L.uShadowTexel, 1 / this.shadowSize);
      gl.uniform1f(L.uShadowStrength, this.shadows ? 0.75 : 0);
      gl.activeTexture(gl.TEXTURE0);
      gl.bindTexture(gl.TEXTURE_2D, this.shadowTex);
      gl.uniform1i(L.uShadowMap, 0);

      gl.uniform1i(L.uPointCount, points.length);
      points.forEach((pt, i) => {
        gl.uniform3f(L['uPointPos[' + i + ']'] || gl.getUniformLocation(p, 'uPointPos[' + i + ']'),
                     pt.pos[0], pt.pos[1], pt.pos[2]);
        gl.uniform3f(L['uPointColor[' + i + ']'] || gl.getUniformLocation(p, 'uPointColor[' + i + ']'),
                     pt.color[0], pt.color[1], pt.color[2]);
        gl.uniform1f(L['uPointRange[' + i + ']'] || gl.getUniformLocation(p, 'uPointRange[' + i + ']'),
                     pt.range);
      });

      const aPos = gl.getAttribLocation(p, 'aPos');
      const aNormal = gl.getAttribLocation(p, 'aNormal');
      const aUv = gl.getAttribLocation(p, 'aUv');

      for (const e of this.entities) {
        if (!e.mesh || !e.mesh.visible) continue;
        const mesh = this.meshes[e.mesh.primitive] || this.meshes[0];
        const model = M.trs(M.v3(e.position[0], e.position[1], e.position[2]),
                            M.v3(e.rotation[0], e.rotation[1], e.rotation[2]),
                            M.v3(e.scale[0], e.scale[1], e.scale[2]));
        gl.uniformMatrix4fv(L.uModel, false, model);
        gl.uniformMatrix3fv(L.uNormalMat, false, M.normalMatrix(model));
        const c = e.mesh.color || [0.8, 0.8, 0.8];
        gl.uniform3f(L.uBaseColor, c[0], c[1], c[2]);
        const em = e.mesh.emission || [0, 0, 0];
        gl.uniform3f(L.uEmission, em[0], em[1], em[2]);
        gl.uniform1f(L.uRoughness, e.mesh.roughness === undefined ? 0.55 : e.mesh.roughness);
        gl.uniform1f(L.uMetallic, e.mesh.metallic === undefined ? 0 : e.mesh.metallic);
        gl.uniform1i(L.uTextureMode, this.textureModes[e.mesh.texture] || 0);

        gl.bindBuffer(gl.ARRAY_BUFFER, mesh.vbo);
        gl.enableVertexAttribArray(aPos);
        gl.vertexAttribPointer(aPos, 3, gl.FLOAT, false, 32, 0);
        gl.enableVertexAttribArray(aNormal);
        gl.vertexAttribPointer(aNormal, 3, gl.FLOAT, false, 32, 12);
        gl.enableVertexAttribArray(aUv);
        gl.vertexAttribPointer(aUv, 2, gl.FLOAT, false, 32, 24);
        gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, mesh.ibo);
        gl.drawElements(gl.TRIANGLES, mesh.count, gl.UNSIGNED_SHORT, 0);
      }
    }

    _boxLines(entity, color) {
      const b = M.entityAabb(entity);
      const { min, max } = b;
      const c = (x, y, z) => [x, y, z];
      const v = [
        c(min.x, min.y, min.z), c(max.x, min.y, min.z), c(max.x, max.y, min.z), c(min.x, max.y, min.z),
        c(min.x, min.y, max.z), c(max.x, min.y, max.z), c(max.x, max.y, max.z), c(min.x, max.y, max.z),
      ];
      const edges = [[0, 1], [1, 2], [2, 3], [3, 0], [4, 5], [5, 6], [6, 7], [7, 4], [0, 4], [1, 5], [2, 6], [3, 7]];
      const out = [];
      for (const [a, b2] of edges) {
        out.push(...v[a], ...color);
        out.push(...v[b2], ...color);
      }
      return out;
    }

    _drawSelection(viewProj) {
      const e = this.getSelected();
      if (!e) return;
      const gl = this.gl;
      gl.enable(gl.BLEND);
      gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
      gl.disable(gl.DEPTH_TEST);
      this._flatDraw(this._boxLines(e, [1.0, 0.62, 0.22, 0.9]), viewProj, M.identity(), 1, 2);
      gl.enable(gl.DEPTH_TEST);
      gl.disable(gl.BLEND);
    }

    gizmoScale() {
      const eye = this.eye();
      const e = this.getSelected();
      if (!e) return 1;
      const d = M.length(M.sub(eye, M.v3(e.position[0], e.position[1], e.position[2])));
      return Math.max(0.4, d * 0.09);
    }

    _gizmoAxes() {
      const e = this.getSelected();
      if (!e) return null;
      const origin = M.v3(e.position[0], e.position[1], e.position[2]);
      const len = this.gizmoScale();
      return {
        origin, len,
        axes: [
          { key: 'x', dir: M.v3(1, 0, 0), color: [0.95, 0.30, 0.32] },
          { key: 'y', dir: M.v3(0, 1, 0), color: [0.42, 0.90, 0.40] },
          { key: 'z', dir: M.v3(0, 0, 1), color: [0.36, 0.55, 0.98] },
        ],
      };
    }

    _drawGizmo(viewProj) {
      const g = this._gizmoAxes();
      if (!g) return;
      const gl = this.gl;
      const data = [];
      for (const axis of g.axes) {
        const end = M.add(g.origin, M.mul(axis.dir, g.len));
        data.push(g.origin.x, g.origin.y, g.origin.z, ...axis.color, 1);
        data.push(end.x, end.y, end.z, ...axis.color, 1);
        // Pointe de la flèche (petit triangle dans le plan perpendiculaire).
        if (this.tool === 'move') {
          const tip = M.add(end, M.mul(axis.dir, g.len * 0.12));
          const side = Math.abs(axis.dir.y) > 0.9 ? M.v3(1, 0, 0) : M.v3(0, 1, 0);
          const perp = M.normalize(M.cross(axis.dir, side));
          for (const s of [-1, 1]) {
            const p1 = M.add(end, M.mul(perp, g.len * 0.06 * s));
            data.push(p1.x, p1.y, p1.z, ...axis.color, 1);
            data.push(tip.x, tip.y, tip.z, ...axis.color, 1);
          }
        }
      }
      gl.disable(gl.DEPTH_TEST);
      this._flatDraw(data, viewProj, M.identity(), 1, 2);
      gl.enable(gl.DEPTH_TEST);
    }

    // --- interaction ----------------------------------------------------
    _localCoords(event) {
      const rect = this.canvas.getBoundingClientRect();
      return {
        x: (event.clientX - rect.left) * (this.width / rect.width),
        y: (event.clientY - rect.top) * (this.height / rect.height),
      };
    }

    rayAt(x, y) {
      const view = this.viewMatrix();
      const proj = M.perspective(60, this.width / this.height, 0.1, 500);
      const inv = M.invert(M.multiply(proj, view));
      return M.rayFromScreen(inv, x, y, this.width, this.height);
    }

    pick(x, y) {
      const ray = this.rayAt(x, y);
      let best = 0;
      let bestT = Infinity;
      for (const e of this.entities) {
        if (!e.mesh || !e.mesh.visible) continue;
        const { min, max } = M.entityAabb(e);
        const t = M.rayAabb(ray.origin, ray.dir, min, max);
        if (t !== null && t < bestT) { bestT = t; best = e.id; }
      }
      return best;
    }

    // Quel axe du gizmo est sous la souris (en pixels).
    hitGizmo(x, y) {
      const g = this._gizmoAxes();
      if (!g || this.tool === 'select') return null;
      const view = this.viewMatrix();
      const proj = M.perspective(60, this.width / this.height, 0.1, 500);
      const viewProj = M.multiply(proj, view);
      const origin = M.projectToScreen(viewProj, g.origin, this.width, this.height);
      let best = null;
      let bestDist = 12 * (this.width / (this.canvas.clientWidth || this.width));
      for (const axis of g.axes) {
        const end = M.projectToScreen(viewProj, M.add(g.origin, M.mul(axis.dir, g.len)), this.width, this.height);
        const d = M.pointSegmentDistance(x, y, origin.x, origin.y, end.x, end.y);
        if (d.distance < bestDist) { bestDist = d.distance; best = axis; }
      }
      return best;
    }

    _bindInput() {
      const canvas = this.canvas;
      let mode = null;
      let last = null;

      const finish = () => {
        if (this.drag && this.handlers.dragend) this.handlers.dragend(this.drag);
        this.drag = null;
        mode = null;
      };

      canvas.addEventListener('contextmenu', (e) => e.preventDefault());

      canvas.addEventListener('pointerdown', (ev) => {
        canvas.focus();
        const p = this._localCoords(ev);
        canvas.setPointerCapture(ev.pointerId);
        if (ev.button === 2) {                       // orbite
          mode = 'orbit';
          last = { x: ev.clientX, y: ev.clientY };
          return;
        }
        if (ev.button === 1 || (ev.button === 0 && ev.shiftKey)) {   // panoramique
          mode = 'pan';
          last = { x: ev.clientX, y: ev.clientY };
          return;
        }
        if (ev.button !== 0) return;

        const axis = this.hitGizmo(p.x, p.y);
        if (axis) {
          const e = this.getSelected();
          const ray = this.rayAt(p.x, p.y);
          this.drag = {
            id: e.id,
            axis: axis.key,
            dir: axis.dir,
            tool: this.tool,
            start: JSON.parse(JSON.stringify(e)),
            startT: M.closestPointOnAxis(
              M.v3(e.position[0], e.position[1], e.position[2]), axis.dir, ray.origin, ray.dir),
            startAngle: M.angleAroundAxis(
              M.v3(e.position[0], e.position[1], e.position[2]), axis.dir,
              this._rayPointOnPlane(ray, e), M.normalize(M.sub(e.position ? M.v3(e.position[0], e.position[1], e.position[2]) : M.v3(0, 0, 0), this.eye()))),
          };
          mode = 'gizmo';
          return;
        }

        const hit = this.pick(p.x, p.y);
        if (this.handlers.pick) this.handlers.pick(hit);
        if (hit && ev.detail === 2 && this.handlers.focus) this.handlers.focus(hit);
      });

      canvas.addEventListener('pointermove', (ev) => {
        const p = this._localCoords(ev);
        if (mode === 'orbit') {
          this.camera.yaw -= (ev.clientX - last.x) * 0.4;
          this.camera.pitch = Math.max(-89, Math.min(89, this.camera.pitch + (ev.clientY - last.y) * 0.3));
          last = { x: ev.clientX, y: ev.clientY };
          return;
        }
        if (mode === 'pan') {
          const eye = this.eye();
          const forward = M.normalize(M.sub(this.camera.target, eye));
          const right = M.normalize(M.cross(forward, M.v3(0, 1, 0)));
          const up = M.normalize(M.cross(right, forward));
          const scale = this.camera.distance * 0.0016;
          const dx = (ev.clientX - last.x) * scale;
          const dy = (ev.clientY - last.y) * scale;
          this.camera.target = M.sub(this.camera.target, M.add(M.mul(right, dx), M.mul(up, -dy)));
          last = { x: ev.clientX, y: ev.clientY };
          return;
        }
        if (mode === 'gizmo' && this.drag) {
          this._updateDrag(p);
          return;
        }
        // Curseur : signale l'axe survolé.
        canvas.style.cursor = this.hitGizmo(p.x, p.y) ? 'grab' : 'default';
      });

      canvas.addEventListener('pointerup', () => {
        if (mode === 'gizmo') finish();
        mode = null;
      });
      canvas.addEventListener('pointercancel', () => { finish(); });
      canvas.addEventListener('wheel', (ev) => {
        ev.preventDefault();
        this.camera.distance = Math.max(1.5, Math.min(200, this.camera.distance * (1 + Math.sign(ev.deltaY) * 0.12)));
      }, { passive: false });
    }

    _rayPointOnPlane(ray, entity) {
      // Point du rayon à la distance de l'entité : suffit pour l'angle.
      const toEntity = M.sub(M.v3(entity.position[0], entity.position[1], entity.position[2]), ray.origin);
      const t = M.dot(toEntity, ray.dir);
      return M.add(ray.origin, M.mul(ray.dir, t));
    }

    _updateDrag(p) {
      const d = this.drag;
      const ray = this.rayAt(p.x, p.y);
      const start = d.start;
      if (d.tool === 'move') {
        const t = M.closestPointOnAxis(M.v3(start.position[0], start.position[1], start.position[2]),
                                       d.dir, ray.origin, ray.dir);
        let delta = t - d.startT;
        if (this.snap) delta = Math.round(delta / 0.25) * 0.25;
        const pos = [start.position[0], start.position[1], start.position[2]];
        const idx = d.axis === 'x' ? 0 : d.axis === 'y' ? 1 : 2;
        pos[idx] = Math.round((pos[idx] + delta) * 1000) / 1000;
        if (this.handlers.transform) this.handlers.transform(d.id, { position: pos });
      } else if (d.tool === 'rotate') {
        const center = M.v3(start.position[0], start.position[1], start.position[2]);
        const point = this._rayPointOnPlane(ray, start);
        const viewDir = M.normalize(M.sub(center, this.eye()));
        const angle = M.angleAroundAxis(center, d.dir, point, viewDir);
        let delta = angle - d.startAngle;
        if (this.snap) delta = Math.round(delta / 15) * 15;
        const rot = [start.rotation[0], start.rotation[1], start.rotation[2]];
        const idx = d.axis === 'x' ? 0 : d.axis === 'y' ? 1 : 2;
        rot[idx] = Math.round((rot[idx] + delta) * 10) / 10;
        if (this.handlers.transform) this.handlers.transform(d.id, { rotation: rot });
      } else if (d.tool === 'scale') {
        const center = M.v3(start.position[0], start.position[1], start.position[2]);
        const view = this.viewMatrix();
        const proj = M.perspective(60, this.width / this.height, 0.1, 500);
        const vp = M.multiply(proj, view);
        const c2 = M.projectToScreen(vp, center, this.width, this.height);
        const dist = Math.max(20, Math.hypot(p.x - c2.x, p.y - c2.y));
        if (!d.startDist) d.startDist = dist;
        let factor = dist / d.startDist;
        if (this.snap) factor = Math.round(factor * 4) / 4;
        factor = Math.max(0.05, Math.min(20, factor));
        const scale = start.scale.map((s) => Math.round(s * factor * 100) / 100);
        if (this.handlers.transform) this.handlers.transform(d.id, { scale });
      }
    }
  }

  global.ViewportGL = Viewport;
  global.ViewportTextureModes = TEXTURE_MODES;
})(typeof window !== 'undefined' ? window : globalThis);
