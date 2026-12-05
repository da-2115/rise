#include <GLFW/glfw3.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#define EXPORT extern "C" __declspec(dllexport)
#else
#include <dlfcn.h>
#define EXPORT extern "C" __attribute__((visibility("default")))
#endif

namespace {
// Retain the module across synchronous VM calls for live windows.
void pin() {
#ifdef _WIN32
	HMODULE h;
	if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, reinterpret_cast<LPCSTR>(&pin), &h)) {
		throw std::runtime_error("pin failed");
	}
#else
	static void* h = []() {
		Dl_info i{};
		return dladdr(reinterpret_cast<void*>(&pin), &i) ? dlopen(i.dli_fname, RTLD_NOW | RTLD_LOCAL) : nullptr;
	}();
	if (!h) {
		throw std::runtime_error("pin failed");
	}
#endif
}

struct Bounds {
	double lo, hi;
	double norm(double v) const {
		return (v - lo) / (hi - lo);
	}
	double at(double t) const {
		return lo + t * (hi - lo);
	}
};

Bounds bounds(const double* p, size_t n) {
	auto b = std::minmax_element(p, p + n);
	double l = *b.first, h = *b.second;
	if (l == h) {
		double pad = std::max(1., std::abs(l) * .1);
		l -= pad;
		h += pad;
	}
	return {l, h};
}

// Rasterize scalable glyphs once per window, using FreeType.
struct Glyph {
	GLuint tex = 0;
	int w = 0, h = 0, left = 0, top = 0, advance = 0;
};

std::array<Glyph, 128> glyphs{};
void clear_font() {
	for (auto& g : glyphs) {
		if (g.tex) {
			glDeleteTextures(1, &g.tex);
		}
		g = {};
	}
}
void load_font() {
	FT_Library lib;
	if (FT_Init_FreeType(&lib)) {
		throw std::runtime_error("FreeType init");
	}
	FT_Face face = nullptr;
	const char* paths[] = {std::getenv("RISE_FONT"),	   "/System/Library/Fonts/Supplemental/Arial.ttf",	  "/System/Library/Fonts/Helvetica.ttc",
						   "C:/Windows/Fonts/segoeui.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/truetype/liberation2/LiberationSans-Regular.ttf"};
	for (auto path : paths) {
		if (path && !FT_New_Face(lib, path, 0, &face)) {
			break;
		}
	}
	if (!face) {
		FT_Done_FreeType(lib);
		throw std::runtime_error("Set RISE_FONT to a TTF font path");
	}
	FT_Set_Pixel_Sizes(face, 0, 40);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	for (unsigned c = 32; c < 127; c++) {
		if (FT_Load_Char(face, c, FT_LOAD_RENDER)) {
			continue;
		}
		auto slot = face->glyph;
		auto& g = glyphs[c];
		g.w = slot->bitmap.width;
		g.h = slot->bitmap.rows;
		g.left = slot->bitmap_left;
		g.top = slot->bitmap_top;
		g.advance = slot->advance.x >> 6;
		if (!g.w || !g.h) {
			continue;
		}
		std::vector<unsigned char> pixels(g.w * g.h);
		for (int r = 0; r < g.h; r++) {
			for (int k = 0; k < g.w; k++) {
				pixels[r * g.w + k] = slot->bitmap.buffer[r * slot->bitmap.pitch + k];
			}
		}
		glGenTextures(1, &g.tex);
		glBindTexture(GL_TEXTURE_2D, g.tex);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, g.w, g.h, 0, GL_ALPHA, GL_UNSIGNED_BYTE, pixels.data());
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	}
	FT_Done_Face(face);
	FT_Done_FreeType(lib);
	glBindTexture(GL_TEXTURE_2D, 0);
}
void text(double x, double y, const std::string& s, double scale = 1.5) {
	double f = scale * 9. / 40.;
	double baseline = y + scale * 8.;
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glEnable(GL_TEXTURE_2D);
	glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
	for (unsigned char c : s) {
		auto& g = glyphs[c < 128 ? c : '?'];
		if (g.tex) {
			double a = x + g.left * f, b = baseline - g.top * f;
			glBindTexture(GL_TEXTURE_2D, g.tex);
			glBegin(GL_QUADS);
			glTexCoord2f(0, 0);
			glVertex2d(a, b);
			glTexCoord2f(1, 0);
			glVertex2d(a + g.w * f, b);
			glTexCoord2f(1, 1);
			glVertex2d(a + g.w * f, b + g.h * f);
			glTexCoord2f(0, 1);
			glVertex2d(a, b + g.h * f);
			glEnd();
		}
		x += g.advance * f;
	}
	glDisable(GL_TEXTURE_2D);
	glDisable(GL_BLEND);
}
std::string num(double x) {
	char b[40];
	std::snprintf(b, sizeof b, "%.4g", x);
	return b;
}
void color(double t, int map) {
	t = std::clamp(t, 0., 1.);
	if (map == 1) {
		glColor3d(t, .2, 1 - t);
	} else if (map == 2) {
		glColor3d(t, t, t);
	} else {
		const double c[][3] = {{.267, .005, .329}, {.23, .32, .55}, {.13, .57, .55}, {.37, .79, .38}, {.99, .91, .14}};
		int i = std::min(3, int(t * 4));
		double f = t * 4 - i;
		glColor3d(c[i][0] * (1 - f) + c[i + 1][0] * f, c[i][1] * (1 - f) + c[i + 1][1] * f, c[i][2] * (1 - f) + c[i + 1][2] * f);
	}
}
struct Plot {
	GLFWwindow* w = nullptr;
	std::vector<double> data;
	std::string title, x = "X", y = "Y", z = "Z", legend = "Data";
	bool surface = false, scatter = false, grid = true, heatmap = false;
	int map = 0;
	double zoom = 1, yaw = 35, pitch = 30, mx = 0, my = 0;
	bool drag = false;
};
Plot live;
void scroll(GLFWwindow* w, double, double dy) {
	auto& p = *static_cast<Plot*>(glfwGetWindowUserPointer(w));
	p.zoom = std::clamp(p.zoom * std::pow(1.12, dy), .3, 5.);
}
void close(Plot& p) {
	if (p.w) {
		glfwMakeContextCurrent(p.w);
		clear_font();
		glfwDestroyWindow(p.w);
		p.w = nullptr;
		glfwTerminate();
	}
}
void open(Plot& p) {
	if (!glfwInit()) {
		throw std::runtime_error("GLFW init");
	}
	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 2);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
	glfwWindowHint(GLFW_SAMPLES, 4);
	p.w = glfwCreateWindow(960, 680, p.title.c_str(), nullptr, nullptr);
	if (!p.w) {
		glfwTerminate();
		throw std::runtime_error("window");
	}
	glfwMakeContextCurrent(p.w);
	glfwSwapInterval(1);
	load_font();
	glEnable(GL_MULTISAMPLE);
	glfwSetWindowUserPointer(p.w, &p);
	glfwSetScrollCallback(p.w, scroll);
}
void metadata(Plot& p, const char* t) {
	std::string s = t;
	for (size_t k = 0; (k = s.find("\\n", k)) != std::string::npos;) {
		s.replace(k, 2, "\n");
		++k;
	}
	std::vector<std::string> a;
	size_t pos = 0;
	while (true) {
		auto k = s.find('\n', pos);
		a.push_back(s.substr(pos, k - pos));
		if (k == std::string::npos) {
			break;
		}
		pos = k + 1;
	}
	p.title = a[0];
	if (a.size() > 1) {
		p.x = a[1];
	}
	if (a.size() > 2) {
		p.y = a[2];
	}
	if (a.size() > 3) {
		p.z = a[3];
	}
	if (a.size() > 4) {
		p.legend = a[4];
	}
	if (a.size() > 5) {
		p.grid = a[5] != "0";
	}
	if (a.size() > 6) {
		p.map = std::atoi(a[6].c_str());
	}
}
void data(Plot& p, const double* d, size_t n) {
	if (!d || n < 2) {
		throw std::runtime_error("data");
	}
	for (size_t i = 0; i < n; i++) {
		if (!std::isfinite(d[i])) {
			throw std::runtime_error("nonfinite");
		}
	}
	if (p.surface || p.heatmap) {
		if (d[0] < 2 || d[1] < 2 || d[0] > 10000 || d[1] > 10000 || std::floor(d[0]) != d[0] || std::floor(d[1]) != d[1]) {
			throw std::runtime_error("shape");
		}
		size_t a = d[0], b = d[1];
		if (n != 2 + a + b + a * b) {
			throw std::runtime_error("shape");
		}
	} else if (n % 2) {
		throw std::runtime_error("shape");
	}
	p.data.assign(d, d + n);
}
void frame(Plot& p) {
	glfwPollEvents();
	if (glfwGetKey(p.w, GLFW_KEY_ESCAPE) == GLFW_PRESS) {
		glfwSetWindowShouldClose(p.w, 1);
	}
	glfwMakeContextCurrent(p.w);
	int w, h, fw, fh;
	glfwGetWindowSize(p.w, &w, &h);
	glfwGetFramebufferSize(p.w, &fw, &fh);
	if (w < 200 || h < 200) {
		return;
	}
	double mx, my;
	glfwGetCursorPos(p.w, &mx, &my);
	bool down = glfwGetMouseButton(p.w, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
	if (p.surface && down && p.drag) {
		p.yaw += (mx - p.mx) * .5;
		p.pitch = std::clamp(p.pitch + (my - p.my) * .5, -89., 89.);
	}
	p.mx = mx;
	p.my = my;
	p.drag = down;
	glViewport(0, 0, fw, fh);
	glClearColor(.09, .11, .15, 1);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	glMatrixMode(GL_PROJECTION);
	glLoadIdentity();
	glOrtho(0, w, h, 0, -100, 100);
	glMatrixMode(GL_MODELVIEW);
	glLoadIdentity();
	glDisable(GL_DEPTH_TEST);
	glColor3f(.9, .92, .95);
	text(24, 18, p.title, 2);
	double L = 95, R = w - 45, T = 65, B = h - 85;
	auto d = p.data.data();
	size_t nx = (p.surface || p.heatmap) ? size_t(d[0]) : p.data.size() / 2, ny = (p.surface || p.heatmap) ? size_t(d[1]) : nx;
	const double *x = d + ((p.surface || p.heatmap) ? 2 : 0), *y = x + nx, *z = y + ny;
	auto bx = bounds(x, nx), by = bounds(y, ny);
	if (p.heatmap) {
		auto bz = bounds(z, nx * ny);
		R = w - 130;
		for (size_t j = 0; j < ny; j++) {
			for (size_t i = 0; i < nx; i++) {
				color(bz.norm(z[j * nx + i]), p.map);
				double a = L + (R - L) * i / nx, b = L + (R - L) * (i + 1) / nx, c = T + (B - T) * j / ny, e = T + (B - T) * (j + 1) / ny;
				glBegin(GL_QUADS);
				glVertex2d(a, c);
				glVertex2d(b, c);
				glVertex2d(b, e);
				glVertex2d(a, e);
				glEnd();
			}
		}
		glColor3f(.9, .92, .95);
		text(L, B + 25, p.x);
		text(8, T - 20, p.y);
		for (int i = 0; i < 100; i++) {
			color(i / 99., p.map);
			double yy = B - (B - T) * (i + 1) / 100.;
			glBegin(GL_QUADS);
			glVertex2d(R + 20, yy);
			glVertex2d(R + 40, yy);
			glVertex2d(R + 40, yy + (B - T) / 100.);
			glVertex2d(R + 20, yy + (B - T) / 100.);
			glEnd();
		}
		glColor3f(.9, .92, .95);
		for (int i = 0; i <= 5; i++) {
			text(R + 45, B - (B - T) * i / 5., num(bz.at(i / 5.)), 1.2);
		}
		for (int i = 0; i <= 5; i++) {
			size_t c = i * (nx - 1) / 5, r = i * (ny - 1) / 5;
			text(L + (R - L) * (c + .5) / nx - 8, B + 8, num(x[c]), 1.2);
			text(8, T + (B - T) * (r + .5) / ny, num(y[r]), 1.2);
		}
	} else if (!p.surface) {
		double cx = (bx.lo + bx.hi) / 2, cy = (by.lo + by.hi) / 2, dx = (bx.hi - bx.lo) / 2 / p.zoom, dy = (by.hi - by.lo) / 2 / p.zoom;
		bx = {cx - dx, cx + dx};
		by = {cy - dy, cy + dy};
		for (int i = 0; i <= 5; i++) {
			double t = i / 5., xx = L + t * (R - L), yy = B - t * (B - T);
			if (p.grid) {
				glColor3f(.19, .23, .29);
				glBegin(GL_LINES);
				glVertex2d(xx, T);
				glVertex2d(xx, B);
				glVertex2d(L, yy);
				glVertex2d(R, yy);
				glEnd();
			}
			glColor3f(.8, .83, .88);
			text(xx - 16, B + 12, num(bx.at(t)));
			text(8, yy - 5, num(by.at(t)));
		}
		glColor3f(.8, .83, .88);
		glBegin(GL_LINE_LOOP);
		glVertex2d(L, T);
		glVertex2d(R, T);
		glVertex2d(R, B);
		glVertex2d(L, B);
		glEnd();
		text((L + R) / 2 - 20, B + 42, p.x);
		text(8, T - 25, p.y);
		glEnable(GL_SCISSOR_TEST);
		glScissor(int(L * fw / w), int((h - B) * fh / h), int((R - L) * fw / w), int((B - T) * fh / h));
		glColor3f(.3, .8, 1);
		glLineWidth(2);
		glPointSize(6);
		glBegin(p.scatter ? GL_POINTS : GL_LINE_STRIP);
		for (size_t i = 0; i < nx; i++) {
			glVertex2d(L + bx.norm(x[i]) * (R - L), B - by.norm(y[i]) * (B - T));
		}
		glEnd();
		glDisable(GL_SCISSOR_TEST);
		glColor3f(.3, .8, 1);
		text(R - std::min<double>(R - L, 9 * p.legend.size()), T - 25, p.legend);
	} else {
		auto bz = bounds(z, nx * ny);
		glPushMatrix();
		glTranslated(w * .45, h * .52, 0);
		double s = std::min(w * .28, h * .32) * p.zoom;
		glScaled(s, -s, 1);
		glRotated(p.pitch, 1, 0, 0);
		glRotated(p.yaw, 0, 0, 1);
		glEnable(GL_DEPTH_TEST);
		auto vertex = [&](size_t i, size_t j) {
			double t = bz.norm(z[j * nx + i]);
			color(t, p.map);
			glVertex3d(2 * bx.norm(x[i]) - 1, 2 * by.norm(y[j]) - 1, (2 * t - 1) * .65);
		};
		glBegin(GL_TRIANGLES);
		for (size_t j = 0; j + 1 < ny; j++) {
			for (size_t i = 0; i + 1 < nx; i++) {
				vertex(i, j);
				vertex(i + 1, j);
				vertex(i + 1, j + 1);
				vertex(i, j);
				vertex(i + 1, j + 1);
				vertex(i, j + 1);
			}
		}
		glEnd();
		if (p.grid) {
			glColor3f(.35, .4, .45);
			glBegin(GL_LINES);
			for (int i = 0; i <= 5; i++) {
				double t = -1 + i * .4;
				glVertex3d(t, -1, -.66);
				glVertex3d(t, 1, -.66);
				glVertex3d(-1, t, -.66);
				glVertex3d(1, t, -.66);
			}
			glEnd();
		}
		glDisable(GL_DEPTH_TEST);
		glPopMatrix();
		glColor3f(.9, .92, .95);
		auto axis = [&](int yy, const std::string& label, Bounds b) {
			std::string a = label + ": ";
			for (int i = 0; i <= 5; i++) {
				a += num(b.at(i / 5.)) + "  ";
			}
			text(24, yy, a, 1.2);
		};
		axis(h - 75, p.x, bx);
		axis(h - 55, p.y, by);
		axis(h - 35, p.z, bz);
		if (!p.legend.empty()) {
			text(24, 42, p.legend, 1.2);
		}
		for (int i = 0; i < 100; i++) {
			color(i / 99., p.map);
			double yy = T + (B - T) * (99 - i) / 100.;
			glBegin(GL_QUADS);
			glVertex2d(w - 115, yy);
			glVertex2d(w - 95, yy);
			glVertex2d(w - 95, yy + (B - T) / 100. + 1);
			glVertex2d(w - 115, yy + (B - T) / 100. + 1);
			glEnd();
		}
		glColor3f(.9, .92, .95);
		for (int i = 0; i <= 5; i++) {
			text(w - 88, B - (B - T) * i / 5. - 5, num(bz.at(i / 5.)), 1.2);
		}
		text(w - 115, T - 20, p.z);
	}
	glfwSwapBuffers(p.w);
}
int show(const char* t, const double* d, size_t n, bool surface, bool scatter, bool heatmap = false) {
	if (live.w) {
		return 5;
	}
	Plot p;
	p.surface = surface;
	p.scatter = scatter;
	p.heatmap = heatmap;
	try {
		metadata(p, t);
		data(p, d, n);
		open(p);
		while (!glfwWindowShouldClose(p.w)) {
			frame(p);
		}
		close(p);
		return 0;
	} catch (...) {
		close(p);
		return 4;
	}
}
}
EXPORT int tsharp_ext_v1_line(const char* t, const double* d, size_t n) noexcept {
	return show(t, d, n, false, false);
}
EXPORT int tsharp_ext_v1_scatter(const char* t, const double* d, size_t n) noexcept {
	return show(t, d, n, false, true);
}
EXPORT int tsharp_ext_v1_surface(const char* t, const double* d, size_t n) noexcept {
	return show(t, d, n, true, false);
}
EXPORT int tsharp_ext_v1_live_update(const char* t, const double* d, size_t n) noexcept {
	try {
		pin();
		if (!live.w) {
			metadata(live, t);
			data(live, d, n);
			open(live);
		} else {
			data(live, d, n);
		}
		frame(live);
		if (glfwWindowShouldClose(live.w)) {
			close(live);
			return 6;
		}
		return 0;
	} catch (...) {
		close(live);
		return 4;
	}
}
EXPORT int tsharp_ext_v1_live_finish(const char*, const double*, size_t) noexcept {
	try {
		while (live.w && !glfwWindowShouldClose(live.w)) {
			frame(live);
		}
		close(live);
		return 0;
	} catch (...) {
		close(live);
		return 4;
	}
}

EXPORT int tsharp_ext_v1_heatmap(const char* t, const double* d, size_t n) noexcept {
	return show(t, d, n, false, false, true);
}
