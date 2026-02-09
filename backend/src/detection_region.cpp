#include "detection_region.h"
#include <iostream>
#include <fstream>
#include <iomanip>
#include <cmath>
#include <chrono>
#include <sstream>
#include <unordered_map>
#include <direct.h>  // for _mkdir on Windows

// 静态成员初始化
std::string DetectionRegion::current_test_folder_ = "";

// 是否启用调试日志（Release版本禁用）
#ifdef RELEASE_BUILD
static const bool ENABLE_DEBUG_LOGGING = false;
#else
static const bool ENABLE_DEBUG_LOGGING = true;
#endif

// 全局 raw_points 日志（校准期和检测期共用）
static std::ofstream g_raw_points_log;
static bool g_raw_points_initialized = false;
static int g_raw_points_count = 0;
static const int MAX_RAW_POINTS = 1000000;  // 增加到100万点用于大空间研究

// 生成带时间戳的测试文件夹
std::string DetectionRegion::generateTestFolder() {
    auto now = std::chrono::system_clock::now();
    auto time_t_now = std::chrono::system_clock::to_time_t(now);
    std::tm tm_now;
    localtime_s(&tm_now, &time_t_now);

    // 确保 test_archive 文件夹存在
    _mkdir("f:/unilidar_art/backend/build/bin/test_archive");

    // 使用 test_MMDD_HHmm 格式
    std::ostringstream oss;
    oss << "f:/unilidar_art/backend/build/bin/test_archive/test_"
        << std::setfill('0') << std::setw(2) << (tm_now.tm_mon + 1)
        << std::setfill('0') << std::setw(2) << tm_now.tm_mday
        << "_"
        << std::setfill('0') << std::setw(2) << tm_now.tm_hour
        << std::setfill('0') << std::setw(2) << tm_now.tm_min;

    std::string folder = oss.str();

    // 创建文件夹（Windows）
    _mkdir(folder.c_str());

    printf("📁 Created test folder: %s\n", folder.c_str());
    return folder;
}

// 获取测试文件的完整路径
std::string DetectionRegion::getTestFilePath(const std::string& filename) {
    if (current_test_folder_.empty()) {
        // 如果还没有创建文件夹，使用默认路径
        return "f:/unilidar_art/backend/build/bin/" + filename;
    }
    return current_test_folder_ + "/" + filename;
}

// Shape实现
void Shape::addTriangle(const Triangle& tri) {
    triangles_.push_back(tri);
}

void Shape::addInteractiveTriangle(const Triangle& tri) {
    interactive_triangles_.push_back(tri);
    has_interactive_surface_ = true;
}

// 计算点到三角形的最近点
vec3 Shape::closestPointOnTriangle(const vec3& point, const Triangle& tri) {
    // 使用重心坐标法计算点到三角形的最近点
    vec3 ab = {tri.v1.x - tri.v0.x, tri.v1.y - tri.v0.y, tri.v1.z - tri.v0.z};
    vec3 ac = {tri.v2.x - tri.v0.x, tri.v2.y - tri.v0.y, tri.v2.z - tri.v0.z};
    vec3 ap = {point.x - tri.v0.x, point.y - tri.v0.y, point.z - tri.v0.z};

    // 点积计算
    float d1 = ab.x * ap.x + ab.y * ap.y + ab.z * ap.z;
    float d2 = ac.x * ap.x + ac.y * ap.y + ac.z * ap.z;
    if (d1 <= 0.0f && d2 <= 0.0f) return tri.v0;  // 最近点是v0

    vec3 bp = {point.x - tri.v1.x, point.y - tri.v1.y, point.z - tri.v1.z};
    float d3 = ab.x * bp.x + ab.y * bp.y + ab.z * bp.z;
    float d4 = ac.x * bp.x + ac.y * bp.y + ac.z * bp.z;
    if (d3 >= 0.0f && d4 <= d3) return tri.v1;  // 最近点是v1

    float vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) {
        float v = d1 / (d1 - d3);
        return vec3(tri.v0.x + v * ab.x, tri.v0.y + v * ab.y, tri.v0.z + v * ab.z);  // 在边AB上
    }

    vec3 cp = {point.x - tri.v2.x, point.y - tri.v2.y, point.z - tri.v2.z};
    float d5 = ab.x * cp.x + ab.y * cp.y + ab.z * cp.z;
    float d6 = ac.x * cp.x + ac.y * cp.y + ac.z * cp.z;
    if (d6 >= 0.0f && d5 <= d6) return tri.v2;  // 最近点是v2

    float vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) {
        float w = d2 / (d2 - d6);
        return vec3(tri.v0.x + w * ac.x, tri.v0.y + w * ac.y, tri.v0.z + w * ac.z);  // 在边AC上
    }

    float va = d3 * d6 - d5 * d4;
    if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f) {
        float w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        return vec3(tri.v1.x + w * (tri.v2.x - tri.v1.x),
                    tri.v1.y + w * (tri.v2.y - tri.v1.y),
                    tri.v1.z + w * (tri.v2.z - tri.v1.z));  // 在边BC上
    }

    // 点在三角形内部
    float denom = 1.0f / (va + vb + vc);
    float v = vb * denom;
    float w = vc * denom;
    return vec3(tri.v0.x + ab.x * v + ac.x * w,
                tri.v0.y + ab.y * v + ac.y * w,
                tri.v0.z + ab.z * v + ac.z * w);
}

int64_t Shape::pointToVoxelHash(const vec3& point) const {
    // 将点坐标转换为体素坐标（整数）
    int32_t vx = static_cast<int32_t>(std::floor(point.x / voxel_size_));
    int32_t vy = static_cast<int32_t>(std::floor(point.y / voxel_size_));
    int32_t vz = static_cast<int32_t>(std::floor(point.z / voxel_size_));

    // 将3D体素坐标编码为64位哈希值
    int64_t hash = (static_cast<int64_t>(vx & 0x1FFFFF) << 42) |
                   (static_cast<int64_t>(vy & 0x1FFFFF) << 21) |
                   (static_cast<int64_t>(vz & 0x1FFFFF));
    return hash;
}

void Shape::precomputeInsideVoxels() {
    if (triangles_.empty()) return;

    inside_voxels_.clear();

    // 计算需要检查的体素范围
    int min_vx = static_cast<int>(std::floor(bounds_.min.x / voxel_size_)) - 1;
    int max_vx = static_cast<int>(std::ceil(bounds_.max.x / voxel_size_)) + 1;
    int min_vy = static_cast<int>(std::floor(bounds_.min.y / voxel_size_)) - 1;
    int max_vy = static_cast<int>(std::ceil(bounds_.max.y / voxel_size_)) + 1;
    int min_vz = static_cast<int>(std::floor(bounds_.min.z / voxel_size_)) - 1;
    int max_vz = static_cast<int>(std::ceil(bounds_.max.z / voxel_size_)) + 1;

    int total_voxels = (max_vx - min_vx) * (max_vy - min_vy) * (max_vz - min_vz);
    std::cout << "    Pre-computing inside voxels for mesh..." << std::endl;
    std::cout << "    Voxel grid: " << (max_vx - min_vx) << " x " << (max_vy - min_vy)
              << " x " << (max_vz - min_vz) << " = " << total_voxels << " voxels to check" << std::endl;

    int checked = 0;
    int inside_count = 0;

    // 遍历所有体素，检查中心点是否在mesh内部
    for (int vx = min_vx; vx <= max_vx; vx++) {
        for (int vy = min_vy; vy <= max_vy; vy++) {
            for (int vz = min_vz; vz <= max_vz; vz++) {
                // 体素中心点
                vec3 center(
                    (vx + 0.5f) * voxel_size_,
                    (vy + 0.5f) * voxel_size_,
                    (vz + 0.5f) * voxel_size_
                );

                // 使用射线投射检查是否在内部
                if (containsRayCast(center)) {
                    int64_t hash = (static_cast<int64_t>(vx & 0x1FFFFF) << 42) |
                                   (static_cast<int64_t>(vy & 0x1FFFFF) << 21) |
                                   (static_cast<int64_t>(vz & 0x1FFFFF));
                    inside_voxels_.insert(hash);
                    inside_count++;
                }

                checked++;
                if (checked % 100000 == 0) {
                    std::cout << "    Progress: " << checked << "/" << total_voxels
                              << " (" << (100.0 * checked / total_voxels) << "%)" << std::endl;
                }
            }
        }
    }

    std::cout << "    Pre-computation complete: " << inside_count << " inside voxels" << std::endl;
    use_voxel_acceleration_ = true;
}

// 预计算体素投影表（每个内部体素到交互面的最近点）
void Shape::precomputeVoxelProjections() {
    if (!has_interactive_surface_ || interactive_triangles_.empty()) {
        std::cout << "    No interactive surface, skipping projection precomputation" << std::endl;
        return;
    }

    if (inside_voxels_.empty()) {
        std::cout << "    No inside voxels, skipping projection precomputation" << std::endl;
        return;
    }

    voxel_projection_table_.clear();

    std::cout << "    Pre-computing voxel projections for " << inside_voxels_.size()
              << " voxels onto " << interactive_triangles_.size() << " triangles..." << std::endl;

    int processed = 0;
    for (int64_t hash : inside_voxels_) {
        // 从哈希值恢复体素坐标
        int32_t vx = static_cast<int32_t>((hash >> 42) & 0x1FFFFF);
        int32_t vy = static_cast<int32_t>((hash >> 21) & 0x1FFFFF);
        int32_t vz = static_cast<int32_t>(hash & 0x1FFFFF);

        // 处理符号扩展（21位有符号整数）
        if (vx & 0x100000) vx |= 0xFFE00000;
        if (vy & 0x100000) vy |= 0xFFE00000;
        if (vz & 0x100000) vz |= 0xFFE00000;

        // 体素中心点
        vec3 center(
            (vx + 0.5f) * voxel_size_,
            (vy + 0.5f) * voxel_size_,
            (vz + 0.5f) * voxel_size_
        );

        // 找到最近的交互面三角形上的点
        float minDistSq = std::numeric_limits<float>::max();
        vec3 closestPoint;

        for (const auto& tri : interactive_triangles_) {
            vec3 proj = closestPointOnTriangle(center, tri);
            float dx = proj.x - center.x;
            float dy = proj.y - center.y;
            float dz = proj.z - center.z;
            float distSq = dx * dx + dy * dy + dz * dz;

            if (distSq < minDistSq) {
                minDistSq = distSq;
                closestPoint = proj;
            }
        }

        voxel_projection_table_[hash] = closestPoint;

        processed++;
        if (processed % 1000 == 0) {
            std::cout << "    Projection progress: " << processed << "/" << inside_voxels_.size()
                      << " (" << (100.0 * processed / inside_voxels_.size()) << "%)" << std::endl;
        }
    }

    std::cout << "    Projection precomputation complete: " << voxel_projection_table_.size()
              << " voxel projections" << std::endl;
}

// 获取体素的投影点（根据投影模式）
bool Shape::getVoxelProjection(const vec3& point, vec3& projection) const {
    static int debug_cnt = 0;
    debug_cnt++;

    // 平面投影模式不需要交互面
    if (projection_mode_ == ProjectionMode::PLANE_XOZ ||
        projection_mode_ == ProjectionMode::PLANE_XOY ||
        projection_mode_ == ProjectionMode::PLANE_YOZ) {
        // 直接进行平面投影
        switch (projection_mode_) {
            case ProjectionMode::PLANE_XOZ:
                projection.x = point.x;
                projection.y = 0.0f;
                projection.z = point.z;
                return true;
            case ProjectionMode::PLANE_XOY:
                projection.x = point.x;
                projection.y = point.y;
                projection.z = 0.0f;
                return true;
            case ProjectionMode::PLANE_YOZ:
                projection.x = 0.0f;
                projection.y = point.y;
                projection.z = point.z;
                return true;
            default:
                return false;
        }
    }

    // 径向投影需要交互面
    if (!has_interactive_surface_) {
        if (debug_cnt % 500 == 1) {
            printf("[getVoxelProjection] Shape has NO interactive surface! type=%s, triangles=%zu, interactive_triangles=%zu\n",
                   type_.c_str(), triangles_.size(), interactive_triangles_.size());
        }
        return false;
    }

    // 根据投影模式选择算法
    switch (projection_mode_) {
        case ProjectionMode::RADIAL_FULL:
            return radialProjectFull(point, projection);

        case ProjectionMode::RADIAL_HORIZONTAL:
            return radialProjectHorizontal(point, projection);

        case ProjectionMode::PLANE_XOZ:
            // XOZ平面投影：Y=0（俯视图）
            projection.x = point.x;
            projection.y = 0.0f;
            projection.z = point.z;
            return true;

        case ProjectionMode::PLANE_XOY:
            // XOY平面投影：Z=0（正视图）
            projection.x = point.x;
            projection.y = point.y;
            projection.z = 0.0f;
            return true;

        case ProjectionMode::PLANE_YOZ:
            // YOZ平面投影：X=0（侧视图）
            projection.x = 0.0f;
            projection.y = point.y;
            projection.z = point.z;
            return true;

        case ProjectionMode::NONE:
        default:
            // 不投影 - 直接返回false
            return false;
    }
}

void Shape::finalize() {
    if (triangles_.empty()) return;

    bounds_.min = triangles_[0].v0;
    bounds_.max = triangles_[0].v0;

    for (const auto& tri : triangles_) {
        for (const auto& v : {tri.v0, tri.v1, tri.v2}) {
            bounds_.min.x = std::min(bounds_.min.x, v.x);
            bounds_.min.y = std::min(bounds_.min.y, v.y);
            bounds_.min.z = std::min(bounds_.min.z, v.z);
            bounds_.max.x = std::max(bounds_.max.x, v.x);
            bounds_.max.y = std::max(bounds_.max.y, v.y);
            bounds_.max.z = std::max(bounds_.max.z, v.z);
        }
    }

    std::cout << "    Bounding box: min(" << bounds_.min.x << ", " << bounds_.min.y << ", " << bounds_.min.z
              << ") max(" << bounds_.max.x << ", " << bounds_.max.y << ", " << bounds_.max.z << ")" << std::endl;

    // 对于mesh类型，预计算内部体素以加速contains()检查
    if (type_ == "mesh" && triangles_.size() > 12) {
        precomputeInsideVoxels();
        // 如果有交互面，预计算投影表
        if (has_interactive_surface_) {
            precomputeVoxelProjections();
        }
    }
}

bool Shape::containsRayCast(const vec3& point) const {
    // 快速包围盒检测
    if (!bounds_.contains(point)) {
        return false;
    }

    // 射线投射法：向+X方向发射射线
    vec3 rayDir = {1.0f, 0.0f, 0.0f};
    int intersectionCount = 0;

    for (const auto& tri : triangles_) {
        if (rayIntersectsTriangle(point, rayDir, tri)) {
            intersectionCount++;
        }
    }

    // 奇数个交点=内部
    return (intersectionCount % 2) == 1;
}

bool Shape::contains(const vec3& point) const {
    // 快速包围盒检测
    if (!bounds_.contains(point)) {
        return false;
    }

    // 如果使用体素加速（mesh类型），直接查找哈希表
    if (use_voxel_acceleration_) {
        int64_t hash = pointToVoxelHash(point);
        return inside_voxels_.find(hash) != inside_voxels_.end();
    }

    // 否则使用射线投射法（box类型，只有12个三角形，很快）
    return containsRayCast(point);
}

bool Shape::rayIntersectsTriangle(const vec3& origin, const vec3& dir,
                                   const Triangle& tri) const {
    const float EPSILON = 0.0000001f;

    // 计算边向量
    vec3 edge1 = {tri.v1.x - tri.v0.x, tri.v1.y - tri.v0.y, tri.v1.z - tri.v0.z};
    vec3 edge2 = {tri.v2.x - tri.v0.x, tri.v2.y - tri.v0.y, tri.v2.z - tri.v0.z};

    // 叉乘：dir × edge2
    vec3 h = {
        dir.y * edge2.z - dir.z * edge2.y,
        dir.z * edge2.x - dir.x * edge2.z,
        dir.x * edge2.y - dir.y * edge2.x
    };

    // 点乘：edge1 · h
    float a = edge1.x * h.x + edge1.y * h.y + edge1.z * h.z;

    if (a > -EPSILON && a < EPSILON) {
        return false;  // 射线平行于三角形
    }

    float f = 1.0f / a;
    vec3 s = {origin.x - tri.v0.x, origin.y - tri.v0.y, origin.z - tri.v0.z};
    float u = f * (s.x * h.x + s.y * h.y + s.z * h.z);

    if (u < 0.0f || u > 1.0f) return false;

    vec3 q = {
        s.y * edge1.z - s.z * edge1.y,
        s.z * edge1.x - s.x * edge1.z,
        s.x * edge1.y - s.y * edge1.x
    };

    float v = f * (dir.x * q.x + dir.y * q.y + dir.z * q.z);

    if (v < 0.0f || u + v > 1.0f) return false;

    float t = f * (edge2.x * q.x + edge2.y * q.y + edge2.z * q.z);

    return t > EPSILON;  // 射线正方向有交点
}

// 射线-三角形相交算法（返回t值用于计算交点）
bool Shape::rayIntersectsTriangleT(const vec3& origin, const vec3& dir,
                                    const Triangle& tri, float& t) const {
    const float EPSILON = 0.0000001f;

    // 计算边向量
    vec3 edge1 = {tri.v1.x - tri.v0.x, tri.v1.y - tri.v0.y, tri.v1.z - tri.v0.z};
    vec3 edge2 = {tri.v2.x - tri.v0.x, tri.v2.y - tri.v0.y, tri.v2.z - tri.v0.z};

    // 叉乘：dir × edge2
    vec3 h = {
        dir.y * edge2.z - dir.z * edge2.y,
        dir.z * edge2.x - dir.x * edge2.z,
        dir.x * edge2.y - dir.y * edge2.x
    };

    // 点乘：edge1 · h
    float a = edge1.x * h.x + edge1.y * h.y + edge1.z * h.z;

    if (a > -EPSILON && a < EPSILON) {
        return false;  // 射线平行于三角形
    }

    float f = 1.0f / a;
    vec3 s = {origin.x - tri.v0.x, origin.y - tri.v0.y, origin.z - tri.v0.z};
    float u = f * (s.x * h.x + s.y * h.y + s.z * h.z);

    if (u < 0.0f || u > 1.0f) return false;

    vec3 q = {
        s.y * edge1.z - s.z * edge1.y,
        s.z * edge1.x - s.x * edge1.z,
        s.x * edge1.y - s.y * edge1.x
    };

    float v = f * (dir.x * q.x + dir.y * q.y + dir.z * q.z);

    if (v < 0.0f || u + v > 1.0f) return false;

    t = f * (edge2.x * q.x + edge2.y * q.y + edge2.z * q.z);

    return t > EPSILON;  // 射线正方向有交点
}

// 射线与平面求交：返回t值和交点
// plane_point: 平面上的一点, plane_normal: 平面法向量
static bool rayPlaneIntersection(const vec3& ray_origin, const vec3& ray_dir,
                                  const vec3& plane_point, const vec3& plane_normal,
                                  float& t, vec3& intersection) {
    // 计算射线方向与平面法向量的点积
    float denom = plane_normal.x * ray_dir.x + plane_normal.y * ray_dir.y + plane_normal.z * ray_dir.z;

    // 如果接近0，射线与平面平行
    if (std::abs(denom) < 1e-6f) {
        return false;
    }

    // 计算从射线起点到平面上一点的向量
    vec3 diff = {plane_point.x - ray_origin.x, plane_point.y - ray_origin.y, plane_point.z - ray_origin.z};

    // 计算t值
    t = (diff.x * plane_normal.x + diff.y * plane_normal.y + diff.z * plane_normal.z) / denom;

    // 只接受正方向的交点
    if (t <= 0) {
        return false;
    }

    // 计算交点
    intersection.x = ray_origin.x + ray_dir.x * t;
    intersection.y = ray_origin.y + ray_dir.y * t;
    intersection.z = ray_origin.z + ray_dir.z * t;

    return true;
}

// 完全径向投影：从圆心C向点P方向投射，交互面交点即为投影点
// 新算法：使用平面投影，避免三角形网格量化问题
bool Shape::radialProjectFull(const vec3& point, vec3& projection) const {
    static int debug_cnt = 0;
    static int hit_cnt = 0;
    static int miss_cnt = 0;
    static int no_surface_cnt = 0;
    debug_cnt++;

    if (!has_interactive_surface_ || interactive_triangles_.empty()) {
        no_surface_cnt++;
        if (debug_cnt % 100 == 1) {
            printf("[radialProjectFull] No interactive surface! has=%d, tri_count=%zu, no_surface_calls=%d\n",
                   has_interactive_surface_, interactive_triangles_.size(), no_surface_cnt);
        }
        return false;
    }

    // 计算从圆心到点的方向向量
    float dx = point.x - radial_center_.x;
    float dy = point.y - radial_center_.y;
    float dz = point.z - radial_center_.z;
    float len = std::sqrt(dx * dx + dy * dy + dz * dz);

    if (len < 0.001f) {
        return false;  // 点与圆心重合
    }

    // 归一化方向向量
    vec3 dir = {dx / len, dy / len, dz / len};

    // 新算法：对每个三角形，计算射线与其所在平面的交点
    // 不严格检查交点是否在三角形内，只检查是否在合理范围内
    float minT = std::numeric_limits<float>::max();
    bool hit = false;

    for (const auto& tri : interactive_triangles_) {
        // 计算三角形的平面法向量
        vec3 edge1 = {tri.v1.x - tri.v0.x, tri.v1.y - tri.v0.y, tri.v1.z - tri.v0.z};
        vec3 edge2 = {tri.v2.x - tri.v0.x, tri.v2.y - tri.v0.y, tri.v2.z - tri.v0.z};

        // 叉乘得到法向量
        vec3 normal = {
            edge1.y * edge2.z - edge1.z * edge2.y,
            edge1.z * edge2.x - edge1.x * edge2.z,
            edge1.x * edge2.y - edge1.y * edge2.x
        };

        float norm_len = std::sqrt(normal.x * normal.x + normal.y * normal.y + normal.z * normal.z);
        if (norm_len < 1e-6f) continue;  // 退化三角形

        normal.x /= norm_len;
        normal.y /= norm_len;
        normal.z /= norm_len;

        // 射线与平面求交
        float t;
        vec3 intersection;
        if (!rayPlaneIntersection(radial_center_, dir, tri.v0, normal, t, intersection)) {
            continue;
        }

        // 计算三角形的边界框（扩展一点容差）
        float minX = std::min({tri.v0.x, tri.v1.x, tri.v2.x});
        float maxX = std::max({tri.v0.x, tri.v1.x, tri.v2.x});
        float minY = std::min({tri.v0.y, tri.v1.y, tri.v2.y});
        float maxY = std::max({tri.v0.y, tri.v1.y, tri.v2.y});
        float minZ = std::min({tri.v0.z, tri.v1.z, tri.v2.z});
        float maxZ = std::max({tri.v0.z, tri.v1.z, tri.v2.z});

        // 扩展边界框（允许50%的容差，解决窄三角形问题）
        float expandX = (maxX - minX) * 0.5f + 0.01f;
        float expandY = (maxY - minY) * 0.5f + 0.01f;
        float expandZ = (maxZ - minZ) * 0.5f + 0.01f;

        minX -= expandX; maxX += expandX;
        minY -= expandY; maxY += expandY;
        minZ -= expandZ; maxZ += expandZ;

        // 检查交点是否在扩展的边界框内
        if (intersection.x >= minX && intersection.x <= maxX &&
            intersection.y >= minY && intersection.y <= maxY &&
            intersection.z >= minZ && intersection.z <= maxZ) {

            if (t > 0 && t < minT) {
                minT = t;
                projection = intersection;  // 使用精确的平面交点，不做钳制
                hit = true;
            }
        }
    }

    if (hit) hit_cnt++;
    else miss_cnt++;

    // 每100次调用输出一次详细调试信息
    if (debug_cnt % 100 == 1) {
        printf("[radialProjectFull] center=(%.3f,%.3f,%.3f), point=(%.3f,%.3f,%.3f), dir=(%.3f,%.3f,%.3f)\n",
               radial_center_.x, radial_center_.y, radial_center_.z,
               point.x, point.y, point.z,
               dir.x, dir.y, dir.z);
        printf("[radialProjectFull] tri_count=%zu, result=%s\n",
               interactive_triangles_.size(), hit ? "HIT" : "MISS");
        if (hit) {
            printf("[radialProjectFull] proj=(%.3f,%.3f,%.3f), t=%.3f\n",
                   projection.x, projection.y, projection.z, minT);
        }
        printf("[radialProjectFull] Overall Stats: hit=%d, miss=%d, hit_rate=%.1f%%\n",
               hit_cnt, miss_cnt, 100.0f * hit_cnt / (hit_cnt + miss_cnt + 0.001f));
    }

    return hit;
}

// 水平径向投影：动态圆心（与点同Z），水平方向投射，保持Z坐标
bool Shape::radialProjectHorizontal(const vec3& point, vec3& projection) const {
    if (!has_interactive_surface_ || interactive_triangles_.empty()) {
        return false;
    }

    // 动态圆心：XY使用radial_center_，Z使用点的Z
    vec3 dynamicCenter = {radial_center_.x, radial_center_.y, point.z};

    // 计算水平方向（XY平面上从圆心指向点）
    float dx = point.x - dynamicCenter.x;
    float dy = point.y - dynamicCenter.y;
    float len = std::sqrt(dx * dx + dy * dy);

    if (len < 0.001f) {
        return false;  // 点在圆心正上方/正下方
    }

    // 水平方向向量（Z=0）
    vec3 dir = {dx / len, dy / len, 0.0f};

    // 从动态圆心发射水平射线，找与交互面的交点
    float minT = std::numeric_limits<float>::max();
    bool hit = false;

    for (const auto& tri : interactive_triangles_) {
        float t;
        // 从动态圆心发射射线
        if (rayIntersectsTriangleT(dynamicCenter, dir, tri, t) && t > 0 && t < minT) {
            minT = t;
            projection.x = dynamicCenter.x + dir.x * t;
            projection.y = dynamicCenter.y + dir.y * t;
            projection.z = point.z;  // 保持入侵点的Z坐标
            hit = true;
        }
    }

    return hit;
}

// DetectionRegion实现
DetectionRegion::DetectionRegion(std::string id, std::string name)
    : id_(id), name_(name), enabled_(true),
      baseline_point_count_(0), is_calibrated_(false),
      calibration_start_time_(0.0), calibration_duration_(120.0),  // 增加到120秒用于大空间
      calibration_frame_count_(0), calibration_sum_(0),
      distance_threshold_(0.15f), outlier_threshold_(3),
      voxel_size_(0.15f), changed_voxel_threshold_(20), noise_threshold_(3),
      min_points_per_voxel_(1),  // 验证期/检测期使用阈值1（更敏感）
      min_neighbor_voxels_(0),   // 默认0表示不过滤孤立体素
      debounce_counter_(0), debounce_threshold_(2), last_alert_time_(0.0), cooldown_period_(0.5),
      has_ongoing_event_(false), event_start_time_(0.0),
      last_centroid_(0, 0, 0), last_centroid_time_(0.0), has_last_centroid_(false),
      velocity_threshold_(2.0f),
      time_window_size_(0.5), current_window_start_(0.0),  // 检测窗口0.5秒（更快响应）
      detection_window_start_(0.0), last_changed_voxel_count_(0),
      detection_window_just_completed_(false),  // 初始化窗口完成标志
      sliding_window_size_(0.5),  // 滑动窗口0.5秒（与检测窗口一致！）
      is_in_validation_phase_(false), validation_start_time_(0.0),
      validation_duration_(30.0), validation_window_count_(0),  // 30秒验证期
      dynamic_threshold_(20), validation_complete_(false),
      min_intrusion_points_(30),      // 最小入侵点数阈值（默认30，降低以避免防抖动问题）
      cluster_match_distance_(0.5f),  // cluster匹配距离阈值（0.5米）
      min_cluster_points_(10),        // 最小cluster点数阈值（默认10），低于此值视为杂点
      last_cluster_count_(0),
      last_avg_motion_intensity_(0.0f),
      smooth_hold_frames_(15),        // 平滑保持15帧（约0.5秒@30fps）
      smooth_counter_(0) {}

// 更新滑动窗口（添加新点，移除过期点）
void DetectionRegion::updateSlidingWindow(const std::vector<vec3>& newPoints, double timestamp) {
    // 移除过期的点（超过滑动窗口时间的点）
    double cutoff_time = timestamp - sliding_window_size_;
    auto it = std::remove_if(sliding_window_points_.begin(), sliding_window_points_.end(),
        [cutoff_time](const TimestampedPoint& tp) {
            return tp.timestamp < cutoff_time;
        });
    sliding_window_points_.erase(it, sliding_window_points_.end());

    // 添加新点
    for (const auto& point : newPoints) {
        sliding_window_points_.push_back({point, timestamp});
    }
}

void DetectionRegion::addShape(std::unique_ptr<Shape> shape) {
    shapes_.push_back(std::move(shape));
}

bool DetectionRegion::contains(const vec3& point) const {
    for (const auto& shape : shapes_) {
        if (shape->contains(point)) {
            return true;  // 在任一形状内就算入侵
        }
    }
    return false;
}

void DetectionRegion::startCalibration(double duration_seconds) {
    // 生成新的测试文件夹（只在第一次校准时创建）
    if (current_test_folder_.empty()) {
        current_test_folder_ = generateTestFolder();
    }

    calibration_duration_ = duration_seconds;
    calibration_start_time_ = std::chrono::duration<double>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    calibration_frame_count_ = 0;
    calibration_sum_ = 0;
    baseline_points_.clear();
    baseline_voxels_.clear();
    voxel_hit_counts_.clear();
    is_calibrated_ = false;

    printf("  📊 Starting calibration for '%s' (%.1f seconds)\n", name_.c_str(), duration_seconds);
    printf("  Start time: %.3f\n", calibration_start_time_);
}

int64_t DetectionRegion::pointToVoxelHash(const vec3& point) const {
    // 将点坐标转换为体素坐标（整数）
    int32_t vx = static_cast<int32_t>(std::floor(point.x / voxel_size_));
    int32_t vy = static_cast<int32_t>(std::floor(point.y / voxel_size_));
    int32_t vz = static_cast<int32_t>(std::floor(point.z / voxel_size_));

    // 将3D体素坐标编码为64位哈希值
    // 使用21位表示每个坐标（支持±1048576个体素，约±42米@4cm）
    int64_t hash = (static_cast<int64_t>(vx & 0x1FFFFF) << 42) |
                   (static_cast<int64_t>(vy & 0x1FFFFF) << 21) |
                   (static_cast<int64_t>(vz & 0x1FFFFF));
    return hash;
}

// 辅助函数：从hash解码回体素坐标
static void hashToVoxelCoords(int64_t hash, int32_t& vx, int32_t& vy, int32_t& vz) {
    vx = static_cast<int32_t>((hash >> 42) & 0x1FFFFF);
    vy = static_cast<int32_t>((hash >> 21) & 0x1FFFFF);
    vz = static_cast<int32_t>(hash & 0x1FFFFF);

    // 处理符号位（21位有符号数）
    if (vx & 0x100000) vx |= 0xFFE00000;
    if (vy & 0x100000) vy |= 0xFFE00000;
    if (vz & 0x100000) vz |= 0xFFE00000;
}

// 辅助函数：从体素坐标编码为hash
static int64_t voxelCoordsToHash(int32_t vx, int32_t vy, int32_t vz) {
    int64_t hash = (static_cast<int64_t>(vx & 0x1FFFFF) << 42) |
                   (static_cast<int64_t>(vy & 0x1FFFFF) << 21) |
                   (static_cast<int64_t>(vz & 0x1FFFFF));
    return hash;
}

void DetectionRegion::addCalibrationSample(const std::vector<vec3>& points, double timestamp) {
    // 检查是否还在校准期间
    double elapsed = timestamp - calibration_start_time_;
    if (elapsed >= calibration_duration_) {
        if (!is_calibrated_) {
            // 处理最后一个窗口
            for (const auto& voxel_hash : current_window_voxels_) {
                baseline_voxels_.insert(voxel_hash);
                voxel_hit_counts_[voxel_hash]++;
            }

            // 校准完成 - 使用频率阈值过滤（和research一致：BASELINE_FREQ_THRESHOLD=0.3）
            size_t total_voxels = baseline_voxels_.size();
            std::unordered_set<int64_t> filtered_baseline;

            // 计算窗口数量和频率阈值（和research一致）
            const float BASELINE_FREQ_THRESHOLD = 0.3f;
            int total_windows = static_cast<int>(calibration_duration_ / time_window_size_);
            int freq_threshold = static_cast<int>(total_windows * BASELINE_FREQ_THRESHOLD);

            for (const auto& voxel_hash : baseline_voxels_) {
                if (voxel_hit_counts_[voxel_hash] >= freq_threshold) {
                    filtered_baseline.insert(voxel_hash);
                }
            }

            size_t filtered_count = total_voxels - filtered_baseline.size();
            baseline_voxels_ = std::move(filtered_baseline);

            is_calibrated_ = true;
            baseline_point_count_ = (calibration_frame_count_ > 0) ?
                (calibration_sum_ / static_cast<float>(calibration_frame_count_)) : 0;

            // 方法3: 进入验证阶段
            is_in_validation_phase_ = true;
            validation_start_time_ = timestamp;
            validation_voxel_appearance_.clear();
            validation_window_count_ = 0;
            validation_new_voxels_history_.clear();
            validation_complete_ = false;
            detection_window_start_ = timestamp;  // 初始化检测窗口
            detection_window_points_.clear();

            printf("  ✅ Phase 1 Calibration complete for '%s':\n", name_.c_str());
            printf("     Duration: %.2f seconds\n", elapsed);
            printf("     Frames: %d\n", calibration_frame_count_);
            printf("     Time windows: %d (%.1fs each)\n", total_windows, time_window_size_);
            printf("     Total voxels: %zu\n", total_voxels);
            printf("     Frequency threshold: %d windows (%.0f%%)\n",
                   freq_threshold, BASELINE_FREQ_THRESHOLD * 100);
            printf("     Noise filtered (hit_count < %d): %zu voxels (%.1f%%)\n",
                   freq_threshold, filtered_count,
                   (filtered_count * 100.0f / total_voxels));
            printf("     Phase 1 Baseline: %zu stable voxels\n", baseline_voxels_.size());
            printf("     Avg: %.1f voxels/frame\n", baseline_point_count_);
            printf("  🔄 Starting Phase 2 Validation (%.1f seconds)...\n", validation_duration_);
        }
        return;
    }

    // 保存校准期原始点云数据（使用全局变量，和检测期共用）
    // 仅在Debug模式下保存
    if (ENABLE_DEBUG_LOGGING) {
        if (!g_raw_points_initialized) {
            g_raw_points_log.open(getTestFilePath("raw_points.csv"));
            g_raw_points_log << "timestamp,x,y,z\n";
            g_raw_points_initialized = true;
            g_raw_points_count = 0;
        }

        if (g_raw_points_count < MAX_RAW_POINTS) {
            for (const auto& point : points) {
                if (g_raw_points_count >= MAX_RAW_POINTS) break;
                g_raw_points_log << std::fixed << std::setprecision(3) << timestamp << ","
                              << std::fixed << std::setprecision(4) << point.x << ","
                              << point.y << "," << point.z << "\n";
                g_raw_points_count++;
            }
            g_raw_points_log.flush();
        }
    }

    // 时间窗口逻辑（和research一致：TIME_WINDOW=2.0秒）
    // 初始化第一个窗口
    if (current_window_start_ == 0.0) {
        current_window_start_ = timestamp;
    }

    // 检查是否需要切换到下一个窗口
    if (timestamp >= current_window_start_ + time_window_size_) {
        // 当前窗口结束，记录窗口内出现的体素
        for (const auto& voxel_hash : current_window_voxels_) {
            baseline_voxels_.insert(voxel_hash);
            voxel_hit_counts_[voxel_hash]++;  // 记录在多少个窗口中出现
        }

        // 开始新窗口
        current_window_voxels_.clear();
        current_window_start_ = timestamp;
    }

    // 统计当前帧每个体素的点数（和research逻辑一致）
    std::unordered_map<int64_t, int> voxel_point_counts;
    for (const auto& point : points) {
        int64_t voxel_hash = pointToVoxelHash(point);
        voxel_point_counts[voxel_hash]++;
    }

    // 只记录点数>=5的体素到当前窗口（MIN_POINTS_BASELINE=5，和research一致）
    const int MIN_POINTS_BASELINE = 5;
    for (const auto& [voxel_hash, point_count] : voxel_point_counts) {
        if (point_count >= MIN_POINTS_BASELINE) {
            current_window_voxels_.insert(voxel_hash);
        }
    }

    // 记录校准期间的体素到CSV
    static std::ofstream calib_log;
    static bool calib_log_initialized = false;
    static int calib_row_count = 0;
    const int MAX_ROWS = 500000;  // 增加到50万行用于大空间研究

    if (!calib_log_initialized) {
        calib_log.open(getTestFilePath("calibration_voxels.csv"));
        calib_log << "timestamp,frame,elapsed,voxel_x,voxel_y,voxel_z,hit_count\n";
        calib_log_initialized = true;
        calib_row_count = 0;
    }

    // 只在未达到行数限制时写入（记录当前窗口的体素）
    if (calib_row_count < MAX_ROWS) {
        for (const auto& voxel_hash : current_window_voxels_) {
            if (calib_row_count >= MAX_ROWS) break;

            int32_t vx, vy, vz;
            hashToVoxelCoords(voxel_hash, vx, vy, vz);
            calib_log << std::fixed << std::setprecision(3) << timestamp << ","
                     << calibration_frame_count_ << "," << elapsed << ","
                     << vx << "," << vy << "," << vz << ","
                     << voxel_hit_counts_[voxel_hash] << "\n";
            calib_row_count++;
        }
    }

    // 每100帧刷新一次
    if (calibration_frame_count_ % 100 == 0) {
        calib_log.flush();
        printf("  [Calibration] Frame %d, %.2fs: %d points -> %zu window voxels, total: %zu voxels\n",
               calibration_frame_count_, elapsed, (int)points.size(),
               current_window_voxels_.size(), baseline_voxels_.size());
    }

    calibration_sum_ += current_window_voxels_.size();
    calibration_frame_count_++;
}

int DetectionRegion::countOutliers(const std::vector<vec3>& points) const {
    if (baseline_points_.empty()) return 0;

    int outlier_count = 0;
    float dist_threshold_sq = distance_threshold_ * distance_threshold_;

    // 对当前帧的每个点，计算到baseline点云的最近距离
    for (const auto& p : points) {
        float min_dist_sq = std::numeric_limits<float>::max();

        // 暴力搜索最近邻（对于小点云足够快）
        for (const auto& bp : baseline_points_) {
            float dx = p.x - bp.x;
            float dy = p.y - bp.y;
            float dz = p.z - bp.z;
            float dist_sq = dx*dx + dy*dy + dz*dz;

            if (dist_sq < min_dist_sq) {
                min_dist_sq = dist_sq;
            }
        }

        // 如果最近距离超过阈值，算作远离点
        if (min_dist_sq > dist_threshold_sq) {
            outlier_count++;
        }
    }

    return outlier_count;
}

int DetectionRegion::countChangedVoxels(const std::vector<vec3>& points) const {
    if (baseline_voxels_.empty()) return 0;

    // 保存原始点云数据（使用全局变量，和校准期共用）
    // 仅在Debug模式下保存
    if (ENABLE_DEBUG_LOGGING) {
        double timestamp = std::chrono::duration<double>(
            std::chrono::system_clock::now().time_since_epoch()).count();

        if (g_raw_points_count < MAX_RAW_POINTS) {
            for (const auto& point : points) {
                if (g_raw_points_count >= MAX_RAW_POINTS) break;
                g_raw_points_log << std::fixed << std::setprecision(3) << timestamp << ","
                              << std::fixed << std::setprecision(4) << point.x << ","
                              << point.y << "," << point.z << "\n";
                g_raw_points_count++;
            }
            g_raw_points_log.flush();
        }
    }

    // 统计每个体素内的点数
    std::unordered_map<int64_t, int> voxel_point_counts;
    for (const auto& point : points) {
        int64_t voxel_hash = pointToVoxelHash(point);
        voxel_point_counts[voxel_hash]++;
    }

    // 只保留点数 >= min_points_per_voxel_ 的体素（过滤噪声）
    std::unordered_set<int64_t> current_voxels;
    for (const auto& [voxel_hash, point_count] : voxel_point_counts) {
        if (point_count >= min_points_per_voxel_) {
            current_voxels.insert(voxel_hash);
        }
    }

    // 收集所有新体素（在current中但不在baseline中）
    std::unordered_set<int64_t> new_voxel_set;
    for (const auto& voxel : current_voxels) {
        if (baseline_voxels_.find(voxel) == baseline_voxels_.end()) {
            new_voxel_set.insert(voxel);
        }
    }

    // 邻居过滤：如果min_neighbor_voxels_ > 0，过滤掉孤立的新体素
    int new_voxels = 0;
    if (min_neighbor_voxels_ > 0 && !new_voxel_set.empty()) {
        // 对每个新体素，检查它在new_voxel_set中有多少邻居
        for (const auto& voxel_hash : new_voxel_set) {
            int32_t vx, vy, vz;
            hashToVoxelCoords(voxel_hash, vx, vy, vz);

            int neighbor_count = 0;
            // 检查26个邻居（3x3x3 - 1）
            for (int dx = -1; dx <= 1; dx++) {
                for (int dy = -1; dy <= 1; dy++) {
                    for (int dz = -1; dz <= 1; dz++) {
                        if (dx == 0 && dy == 0 && dz == 0) continue;  // 跳过自己

                        int64_t neighbor_hash = voxelCoordsToHash(vx + dx, vy + dy, vz + dz);
                        if (new_voxel_set.find(neighbor_hash) != new_voxel_set.end()) {
                            neighbor_count++;
                        }
                    }
                }
            }

            // 只有邻居数量 >= 阈值的体素才计入
            if (neighbor_count >= min_neighbor_voxels_) {
                new_voxels++;
            }
        }
    } else {
        // 不过滤，直接计数
        new_voxels = static_cast<int>(new_voxel_set.size());
    }

    // 调试输出
    static int debug_count = 0;
    if (++debug_count % 30 == 0 && !points.empty()) {
        printf("[countChangedVoxels] total_voxels=%zu, current_voxels=%zu, baseline_voxels=%zu, new_voxels=%d, min_points=%d\n",
               voxel_point_counts.size(), current_voxels.size(), baseline_voxels_.size(), new_voxels, min_points_per_voxel_);
    }

    // 记录体素状态到CSV（仅当有新体素时）
    if (new_voxels > 0) {
        static std::ofstream voxel_log;
        static bool voxel_log_initialized = false;
        static int detect_row_count = 0;
        const int MAX_ROWS = 500000;  // 增加到50万行用于大空间研究

        if (!voxel_log_initialized) {
            voxel_log.open(getTestFilePath("voxel_states.csv"));
            voxel_log << "timestamp,voxel_x,voxel_y,voxel_z,point_count\n";
            voxel_log_initialized = true;
            detect_row_count = 0;
        }

        if (detect_row_count < MAX_ROWS) {
            double timestamp = std::chrono::duration<double>(
                std::chrono::system_clock::now().time_since_epoch()).count();

            // 只记录新体素
            for (const auto& voxel_hash : current_voxels) {
                if (detect_row_count >= MAX_ROWS) break;

                if (baseline_voxels_.find(voxel_hash) == baseline_voxels_.end()) {
                    int32_t vx, vy, vz;
                    hashToVoxelCoords(voxel_hash, vx, vy, vz);
                    int point_count = voxel_point_counts.at(voxel_hash);
                    voxel_log << std::fixed << std::setprecision(3) << timestamp << ","
                             << vx << "," << vy << "," << vz << "," << point_count << "\n";
                    detect_row_count++;
                }
            }
            voxel_log.flush();
        }
    }

    return new_voxels;
}

int DetectionRegion::processDetectionWindow(const std::vector<vec3>& points, double timestamp) {
    // 初始化检测窗口
    if (detection_window_start_ == 0.0) {
        detection_window_start_ = timestamp;
    }

    // 累积当前帧的点到检测窗口
    detection_window_points_.insert(detection_window_points_.end(), points.begin(), points.end());

    // 检查是否需要计算（窗口已满2秒）
    if (timestamp >= detection_window_start_ + time_window_size_) {
        // 窗口完成，计算changed_voxels
        last_changed_voxel_count_ = countChangedVoxels(detection_window_points_);

        // 方法3: 验证阶段处理
        if (is_in_validation_phase_ && !validation_complete_) {
            double validation_elapsed = timestamp - validation_start_time_;
            validation_window_count_++;

            // 跳过第一个窗口（可能有边界不稳定问题）
            if (validation_window_count_ > 1) {
                // 记录验证期的new_voxels（从第二个窗口开始）
                validation_new_voxels_history_.push_back(last_changed_voxel_count_);
            }

            // 统计验证期每个体素的出现次数
            std::unordered_map<int64_t, int> voxel_point_counts;
            for (const auto& point : detection_window_points_) {
                int64_t voxel_hash = pointToVoxelHash(point);
                voxel_point_counts[voxel_hash]++;
            }

            // 记录点数>=1的体素（MIN_POINTS_DETECT=1）
            for (const auto& [voxel_hash, point_count] : voxel_point_counts) {
                if (point_count >= min_points_per_voxel_) {
                    validation_voxel_appearance_[voxel_hash]++;
                }
            }

            printf("[Validation] Window #%d: %.1fs elapsed, new_voxels=%d\n",
                   validation_window_count_, validation_elapsed, last_changed_voxel_count_);

            // 检查验证期是否结束
            if (validation_elapsed >= validation_duration_) {
                // 验证期结束，扩展baseline并计算动态阈值
                // 新方案：将验证期所有体素加入baseline（不使用频率过滤）
                // 这样可以确保"校准后 & 入侵前"零误报

                // 找出需要添加到baseline的体素（所有验证期出现的体素）
                size_t baseline_before = baseline_voxels_.size();
                int added_count = 0;
                for (const auto& [voxel_hash, count] : validation_voxel_appearance_) {
                    if (baseline_voxels_.find(voxel_hash) == baseline_voxels_.end()) {
                        baseline_voxels_.insert(voxel_hash);
                        added_count++;
                    }
                }

                // 基于扩展后的baseline重新计算验证期的changed_voxel_count
                // 这是关键：动态阈值必须基于扩展后的baseline计算
                std::vector<int> recalculated_new_voxels;

                // 遍历验证期每个窗口的体素，重新计算new_voxels
                // 由于我们没有保存每个窗口的体素详情，使用简化方案：
                // 扩展后的baseline包含了验证期所有体素，所以验证期的new_voxels应该接近0
                // 动态阈值设为一个较小的固定值（基于research结果：入侵前噪声2-18）
                const int SAFETY_MARGIN = 5;
                int estimated_noise_max = 15;  // 基于research结果的估计值
                dynamic_threshold_ = estimated_noise_max + SAFETY_MARGIN;

                // 更新实际使用的阈值
                changed_voxel_threshold_ = dynamic_threshold_;

                printf("  ✅ Phase 2 Validation complete:\n");
                printf("     Validation windows: %d\n", validation_window_count_);
                printf("     Baseline extended: %zu -> %zu (+%d voxels, all validation voxels)\n",
                       baseline_before, baseline_voxels_.size(), added_count);
                printf("     Dynamic threshold: %d (estimated_noise_max=%d + %d)\n",
                       dynamic_threshold_, estimated_noise_max, SAFETY_MARGIN);
                printf("  🎯 Detection ready with dynamic threshold=%d\n", dynamic_threshold_);

                is_in_validation_phase_ = false;
                validation_complete_ = true;

                // 重置 last_changed_voxel_count_，避免检测期开始时使用验证期的旧值
                last_changed_voxel_count_ = 0;
            }
        }

        // 调试输出
        static int window_count = 0;
        if (!is_in_validation_phase_) {
            printf("[DetectionWindow] Window #%d complete: %.1fs, %zu points, changed_voxels=%d, threshold=%d\n",
                   ++window_count, time_window_size_, detection_window_points_.size(),
                   last_changed_voxel_count_, changed_voxel_threshold_);
        }

        // 标记窗口刚完成（用于同步prev_clusters_更新）
        detection_window_just_completed_ = true;

        // 清空窗口，开始新窗口
        detection_window_points_.clear();
        detection_window_start_ = timestamp;
    } else {
        // 窗口未完成
        detection_window_just_completed_ = false;
    }

    // 返回当前的changed_voxel_count（窗口内使用上次计算的值）
    return last_changed_voxel_count_;
}


std::vector<Cluster> DetectionRegion::performDBSCAN(const std::vector<vec3>& points) const {
    std::vector<Cluster> clusters;
    if (points.empty()) return clusters;

    // ========== 第一步：将点云转换为体素 ==========
    // 使用unordered_map存储每个体素的信息
    struct VoxelInfo {
        int64_t hash;
        int32_t vx, vy, vz;  // 体素坐标
        vec3 centroid;       // 体素中心点
        int point_count;     // 该体素内的点数
    };

    std::unordered_map<int64_t, VoxelInfo> voxel_map;

    for (const auto& point : points) {
        int64_t hash = pointToVoxelHash(point);

        if (voxel_map.find(hash) == voxel_map.end()) {
            // 新体素：计算体素坐标和中心点
            int32_t vx = static_cast<int32_t>(std::floor(point.x / voxel_size_));
            int32_t vy = static_cast<int32_t>(std::floor(point.y / voxel_size_));
            int32_t vz = static_cast<int32_t>(std::floor(point.z / voxel_size_));

            VoxelInfo info;
            info.hash = hash;
            info.vx = vx;
            info.vy = vy;
            info.vz = vz;
            // 体素中心点 = (vx + 0.5) * voxel_size
            info.centroid.x = (vx + 0.5f) * voxel_size_;
            info.centroid.y = (vy + 0.5f) * voxel_size_;
            info.centroid.z = (vz + 0.5f) * voxel_size_;
            info.point_count = 1;
            voxel_map[hash] = info;
        } else {
            voxel_map[hash].point_count++;
        }
    }

    // 转换为vector以便DBSCAN处理
    std::vector<VoxelInfo> voxels;
    voxels.reserve(voxel_map.size());
    for (const auto& pair : voxel_map) {
        voxels.push_back(pair.second);
    }

    if (voxels.empty()) return clusters;

    // ========== 第二步：在体素中心点上进行DBSCAN ==========
    const int UNCLASSIFIED = -1;
    const int NOISE = -2;
    std::vector<int> labels(voxels.size(), UNCLASSIFIED);

    // 邻域查询：基于体素中心点距离
    auto regionQuery = [&](size_t idx) -> std::vector<size_t> {
        std::vector<size_t> neighbors;
        float eps_sq = dbscan_config_.epsilon * dbscan_config_.epsilon;
        for (size_t i = 0; i < voxels.size(); i++) {
            float dx = voxels[i].centroid.x - voxels[idx].centroid.x;
            float dy = voxels[i].centroid.y - voxels[idx].centroid.y;
            float dz = voxels[i].centroid.z - voxels[idx].centroid.z;
            if (dx*dx + dy*dy + dz*dz <= eps_sq) {
                neighbors.push_back(i);
            }
        }
        return neighbors;
    };

    int cluster_id = 0;
    for (size_t i = 0; i < voxels.size(); i++) {
        if (labels[i] != UNCLASSIFIED) continue;

        std::vector<size_t> neighbors = regionQuery(i);
        if (neighbors.size() < static_cast<size_t>(dbscan_config_.minPoints)) {
            labels[i] = NOISE;
            continue;
        }

        labels[i] = cluster_id;
        std::vector<size_t> seeds = neighbors;
        size_t seed_idx = 0;

        while (seed_idx < seeds.size()) {
            size_t current = seeds[seed_idx++];
            if (labels[current] == NOISE) {
                labels[current] = cluster_id;
            }
            if (labels[current] != UNCLASSIFIED) continue;

            labels[current] = cluster_id;
            std::vector<size_t> current_neighbors = regionQuery(current);
            if (current_neighbors.size() >= static_cast<size_t>(dbscan_config_.minPoints)) {
                seeds.insert(seeds.end(), current_neighbors.begin(), current_neighbors.end());
            }
        }
        cluster_id++;
    }

    // ========== 第三步：构建聚类结果 ==========
    for (int cid = 0; cid < cluster_id; cid++) {
        Cluster cluster;
        vec3 sum(0, 0, 0);
        int total_points = 0;

        // 收集属于该cluster的所有体素
        std::vector<const VoxelInfo*> cluster_voxels;
        for (size_t i = 0; i < voxels.size(); i++) {
            if (labels[i] == cid) {
                cluster_voxels.push_back(&voxels[i]);
                // 使用体素中心点作为cluster的点
                cluster.points.push_back(voxels[i].centroid);
                sum.x += voxels[i].centroid.x;
                sum.y += voxels[i].centroid.y;
                sum.z += voxels[i].centroid.z;
                total_points += voxels[i].point_count;
            }
        }

        if (cluster_voxels.empty()) continue;

        // 过滤掉体素数太少的cluster（视为杂点）
        // 注意：这里用体素数而不是点数，因为我们在体素级别聚类
        if (static_cast<int>(cluster_voxels.size()) < min_cluster_points_) {
            continue;  // 跳过这个cluster
        }

        cluster.point_count = total_points;  // 保存原始点数（用于统计）

        // 计算质心（基于体素中心点）
        cluster.centroid.x = sum.x / cluster_voxels.size();
        cluster.centroid.y = sum.y / cluster_voxels.size();
        cluster.centroid.z = sum.z / cluster_voxels.size();

        // 计算边界框（基于体素边界，更稳定）
        const VoxelInfo* first = cluster_voxels[0];
        cluster.bbox_min.x = first->vx * voxel_size_;
        cluster.bbox_min.y = first->vy * voxel_size_;
        cluster.bbox_min.z = first->vz * voxel_size_;
        cluster.bbox_max.x = (first->vx + 1) * voxel_size_;
        cluster.bbox_max.y = (first->vy + 1) * voxel_size_;
        cluster.bbox_max.z = (first->vz + 1) * voxel_size_;

        for (const auto* voxel : cluster_voxels) {
            float vmin_x = voxel->vx * voxel_size_;
            float vmin_y = voxel->vy * voxel_size_;
            float vmin_z = voxel->vz * voxel_size_;
            float vmax_x = (voxel->vx + 1) * voxel_size_;
            float vmax_y = (voxel->vy + 1) * voxel_size_;
            float vmax_z = (voxel->vz + 1) * voxel_size_;

            cluster.bbox_min.x = std::min(cluster.bbox_min.x, vmin_x);
            cluster.bbox_min.y = std::min(cluster.bbox_min.y, vmin_y);
            cluster.bbox_min.z = std::min(cluster.bbox_min.z, vmin_z);
            cluster.bbox_max.x = std::max(cluster.bbox_max.x, vmax_x);
            cluster.bbox_max.y = std::max(cluster.bbox_max.y, vmax_y);
            cluster.bbox_max.z = std::max(cluster.bbox_max.z, vmax_z);
        }

        clusters.push_back(cluster);
    }

    return clusters;
}

std::vector<ProjectedPoint> DetectionRegion::projectToClusters(const std::vector<Cluster>& clusters) const {
    std::vector<ProjectedPoint> projections;
    if (interaction_planes_.empty() || clusters.empty()) return projections;

    for (const auto& cluster : clusters) {
        for (const auto& plane : interaction_planes_) {
            ProjectedPoint proj;
            proj.original = cluster.centroid;

            vec3 to_point(cluster.centroid.x - plane.origin.x,
                         cluster.centroid.y - plane.origin.y,
                         cluster.centroid.z - plane.origin.z);
            float dist = to_point.x * plane.normal.x +
                        to_point.y * plane.normal.y +
                        to_point.z * plane.normal.z;

            proj.projected.x = cluster.centroid.x - dist * plane.normal.x;
            proj.projected.y = cluster.centroid.y - dist * plane.normal.y;
            proj.projected.z = cluster.centroid.z - dist * plane.normal.z;
            proj.distance = std::abs(dist);

            projections.push_back(proj);
        }
    }

    return projections;
}

json DetectionRegion::toJson() const {
    json j;
    j["id"] = id_;
    j["name"] = name_;
    j["enabled"] = enabled_;
    j["shape_count"] = shapes_.size();
    j["calibrated"] = is_calibrated_;
    j["baseline_count"] = baseline_point_count_;
    return j;
}

// 序列化校准数据（用于持久化）
json DetectionRegion::calibrationToJson() const {
    json j;
    j["region_id"] = id_;
    j["region_name"] = name_;
    j["is_calibrated"] = is_calibrated_;
    j["validation_complete"] = validation_complete_;
    j["baseline_point_count"] = baseline_point_count_;
    j["dynamic_threshold"] = dynamic_threshold_;
    j["voxel_size"] = voxel_size_;
    j["changed_voxel_threshold"] = changed_voxel_threshold_;

    // 保存baseline体素（转换为数组）
    json voxels = json::array();
    for (int64_t hash : baseline_voxels_) {
        voxels.push_back(hash);
    }
    j["baseline_voxels"] = voxels;

    // 保存体素hit counts
    json hit_counts = json::object();
    for (const auto& [hash, count] : voxel_hit_counts_) {
        hit_counts[std::to_string(hash)] = count;
    }
    j["voxel_hit_counts"] = hit_counts;

    return j;
}

// 从JSON恢复校准数据
void DetectionRegion::loadCalibrationFromJson(const json& j) {
    if (j.contains("is_calibrated")) is_calibrated_ = j["is_calibrated"];
    if (j.contains("validation_complete")) validation_complete_ = j["validation_complete"];
    if (j.contains("baseline_point_count")) baseline_point_count_ = j["baseline_point_count"];
    if (j.contains("dynamic_threshold")) dynamic_threshold_ = j["dynamic_threshold"];
    if (j.contains("voxel_size")) voxel_size_ = j["voxel_size"];
    if (j.contains("changed_voxel_threshold")) changed_voxel_threshold_ = j["changed_voxel_threshold"];

    // 恢复baseline体素
    baseline_voxels_.clear();
    if (j.contains("baseline_voxels")) {
        for (const auto& hash : j["baseline_voxels"]) {
            baseline_voxels_.insert(hash.get<int64_t>());
        }
    }

    // 恢复体素hit counts
    voxel_hit_counts_.clear();
    if (j.contains("voxel_hit_counts")) {
        for (const auto& [key, value] : j["voxel_hit_counts"].items()) {
            voxel_hit_counts_[std::stoll(key)] = value.get<int>();
        }
    }

    std::cout << "[DetectionRegion] Loaded calibration for '" << name_ << "': "
              << baseline_voxels_.size() << " baseline voxels, threshold=" << dynamic_threshold_
              << ", is_calibrated=" << is_calibrated_ << ", validation_complete=" << validation_complete_ << std::endl;
}

// ShapeFactory实现
std::unique_ptr<Shape> ShapeFactory::createBox(vec3 center, vec3 size) {
    auto shape = std::make_unique<Shape>("box");

    float hx = size.x / 2.0f;
    float hy = size.y / 2.0f;
    float hz = size.z / 2.0f;

    // 8个顶点
    vec3 v000(center.x - hx, center.y - hy, center.z - hz);
    vec3 v001(center.x - hx, center.y - hy, center.z + hz);
    vec3 v010(center.x - hx, center.y + hy, center.z - hz);
    vec3 v011(center.x - hx, center.y + hy, center.z + hz);
    vec3 v100(center.x + hx, center.y - hy, center.z - hz);
    vec3 v101(center.x + hx, center.y - hy, center.z + hz);
    vec3 v110(center.x + hx, center.y + hy, center.z - hz);
    vec3 v111(center.x + hx, center.y + hy, center.z + hz);
    
    // 6个面，每面2个三角形
    // 前面 (+X)
    shape->addTriangle(Triangle(v100, v101, v111));
    shape->addTriangle(Triangle(v100, v111, v110));
    
    // 后面 (-X)
    shape->addTriangle(Triangle(v000, v011, v001));
    shape->addTriangle(Triangle(v000, v010, v011));
    
    // 右面 (+Y)
    shape->addTriangle(Triangle(v010, v110, v111));
    shape->addTriangle(Triangle(v010, v111, v011));
    
    // 左面 (-Y)
    shape->addTriangle(Triangle(v000, v001, v101));
    shape->addTriangle(Triangle(v000, v101, v100));
    
    // 顶面 (+Z)
    shape->addTriangle(Triangle(v001, v011, v111));
    shape->addTriangle(Triangle(v001, v111, v101));
    
    // 底面 (-Z)
    shape->addTriangle(Triangle(v000, v100, v110));
    shape->addTriangle(Triangle(v000, v110, v010));
    
    shape->finalize();
    return shape;
}

std::unique_ptr<Shape> ShapeFactory::createFromJson(const json& j) {
    std::string type = j["type"];

    if (type == "box") {
        // 使用double类型获取JSON值，然后转换为float
        vec3 center(
            static_cast<float>(j["center"]["x"].get<double>()),
            static_cast<float>(j["center"]["y"].get<double>()),
            static_cast<float>(j["center"]["z"].get<double>())
        );
        vec3 size(
            static_cast<float>(j["size"]["x"].get<double>()),
            static_cast<float>(j["size"]["y"].get<double>()),
            static_cast<float>(j["size"]["z"].get<double>())
        );

        return createBox(center, size);
    }
    else if (type == "mesh") {
        // 从三角网格数据创建Shape
        auto shape = std::make_unique<Shape>("mesh");

        // 获取顶点数组（扁平化的 [x0,y0,z0, x1,y1,z1, ...]）
        const auto& vertices = j["vertices"];
        // 获取面索引数组（每3个索引构成一个三角形）
        const auto& indices = j["indices"];

        std::cout << "[ShapeFactory] Creating mesh with "
                  << vertices.size() / 3 << " vertices, "
                  << indices.size() / 3 << " triangles" << std::endl;

        // 遍历面索引，创建三角形
        for (size_t i = 0; i < indices.size(); i += 3) {
            int i0 = indices[i].get<int>();
            int i1 = indices[i + 1].get<int>();
            int i2 = indices[i + 2].get<int>();

            vec3 v0(
                static_cast<float>(vertices[i0 * 3].get<double>()),
                static_cast<float>(vertices[i0 * 3 + 1].get<double>()),
                static_cast<float>(vertices[i0 * 3 + 2].get<double>())
            );
            vec3 v1(
                static_cast<float>(vertices[i1 * 3].get<double>()),
                static_cast<float>(vertices[i1 * 3 + 1].get<double>()),
                static_cast<float>(vertices[i1 * 3 + 2].get<double>())
            );
            vec3 v2(
                static_cast<float>(vertices[i2 * 3].get<double>()),
                static_cast<float>(vertices[i2 * 3 + 1].get<double>()),
                static_cast<float>(vertices[i2 * 3 + 2].get<double>())
            );

            shape->addTriangle(Triangle(v0, v1, v2));
        }

        // 解析交互面数据（如果存在）
        if (j.contains("interactiveVertices") && j.contains("interactiveIndices")) {
            const auto& interactiveVertices = j["interactiveVertices"];
            const auto& interactiveIndices = j["interactiveIndices"];

            std::cout << "[ShapeFactory] Adding interactive surface with "
                      << interactiveVertices.size() / 3 << " vertices, "
                      << interactiveIndices.size() / 3 << " triangles" << std::endl;

            for (size_t i = 0; i < interactiveIndices.size(); i += 3) {
                int i0 = interactiveIndices[i].get<int>();
                int i1 = interactiveIndices[i + 1].get<int>();
                int i2 = interactiveIndices[i + 2].get<int>();

                vec3 v0(
                    static_cast<float>(interactiveVertices[i0 * 3].get<double>()),
                    static_cast<float>(interactiveVertices[i0 * 3 + 1].get<double>()),
                    static_cast<float>(interactiveVertices[i0 * 3 + 2].get<double>())
                );
                vec3 v1(
                    static_cast<float>(interactiveVertices[i1 * 3].get<double>()),
                    static_cast<float>(interactiveVertices[i1 * 3 + 1].get<double>()),
                    static_cast<float>(interactiveVertices[i1 * 3 + 2].get<double>())
                );
                vec3 v2(
                    static_cast<float>(interactiveVertices[i2 * 3].get<double>()),
                    static_cast<float>(interactiveVertices[i2 * 3 + 1].get<double>()),
                    static_cast<float>(interactiveVertices[i2 * 3 + 2].get<double>())
                );

                shape->addInteractiveTriangle(Triangle(v0, v1, v2));
            }
        }

        shape->finalize();
        std::cout << "[ShapeFactory] Mesh created with "
                  << shape->getTriangleCount() << " triangles";
        if (shape->hasInteractiveSurface()) {
            std::cout << ", " << shape->getInteractiveTriangleCount() << " interactive triangles"
                      << ", " << shape->getProjectionTableSize() << " projection entries";
        }
        std::cout << std::endl;

        return shape;
    }
    else {
        throw std::runtime_error("Unknown shape type: " + type);
    }
}

// IntrusionDetector实现
void IntrusionDetector::setRegions(std::vector<DetectionRegion>&& regions) {
    std::lock_guard<std::recursive_mutex> lock(regions_mutex_);
    regions_ = std::move(regions);
}

void IntrusionDetector::addRegion(DetectionRegion&& region) {
    std::lock_guard<std::recursive_mutex> lock(regions_mutex_);
    regions_.push_back(std::move(region));
}

void IntrusionDetector::clearRegions() {
    std::lock_guard<std::recursive_mutex> lock(regions_mutex_);
    regions_.clear();
}

void IntrusionDetector::updateDBSCANConfig(const std::string& region_id, const DBSCANConfig& config) {
    std::lock_guard<std::recursive_mutex> lock(regions_mutex_);
    if (region_id.empty()) {
        for (auto& region : regions_) {
            region.setDBSCANConfig(config);
        }
    } else {
        for (auto& region : regions_) {
            if (region.getId() == region_id) {
                region.setDBSCANConfig(config);
                break;
            }
        }
    }
}

void IntrusionDetector::updateInteractionPlanes(const std::string& region_id, const std::vector<InteractionPlane>& planes) {
    std::lock_guard<std::recursive_mutex> lock(regions_mutex_);
    if (region_id.empty()) {
        for (auto& region : regions_) {
            region.setInteractionPlanes(planes);
        }
    } else {
        for (auto& region : regions_) {
            if (region.getId() == region_id) {
                region.setInteractionPlanes(planes);
                break;
            }
        }
    }
}

void IntrusionDetector::updateProjectionConfig(const std::string& region_id, ProjectionMode mode, const vec3& radialCenter) {
    std::lock_guard<std::recursive_mutex> lock(regions_mutex_);
    std::string mode_str = (mode == ProjectionMode::NONE) ? "none" :
                           (mode == ProjectionMode::RADIAL_FULL) ? "radial_full" : "radial_horizontal";
    std::cout << "[IntrusionDetector] Updating projection config: mode=" << mode_str
              << ", center=(" << radialCenter.x << ", " << radialCenter.y << ", " << radialCenter.z << ")" << std::endl;

    if (region_id.empty()) {
        for (auto& region : regions_) {
            region.setProjectionMode(mode);
            region.setRadialCenter(radialCenter);
        }
    } else {
        for (auto& region : regions_) {
            if (region.getId() == region_id) {
                region.setProjectionMode(mode);
                region.setRadialCenter(radialCenter);
                break;
            }
        }
    }
}

IntrusionResult IntrusionDetector::checkIntrusion(
    const std::vector<vec3>& points,
    double timestamp) {

    IntrusionResult result;
    result.events = std::vector<IntrusionEvent>();
    result.intrusion_indices = std::unordered_set<size_t>();
    result.changed_voxel_count = 0;
    result.motion_intensity = 0.0f;
    result.cluster_count = 0;
    result.avg_motion_intensity = 0.0f;
    result.max_motion_intensity = 0.0f;
    result.per_cluster_intensity = std::vector<float>();

    // 获取互斥锁保护 regions_ 的访问
    std::lock_guard<std::recursive_mutex> lock(regions_mutex_);

    // 如果没有区域，直接返回空结果
    if (regions_.empty()) {
        return result;
    }

    // 打开数据记录文件（追加模式）- 仅在Debug模式下
    static std::ofstream debug_log;
    static std::ofstream pointcloud_log;
    static bool log_initialized = false;
    if (ENABLE_DEBUG_LOGGING && !log_initialized) {
        debug_log.open(DetectionRegion::getTestFilePath("intrusion_debug.csv"));
        debug_log << "timestamp,region_id,point_count,baseline,changed_voxel_count,cluster_count,projection_count,"
                  << "centroid_x,centroid_y,centroid_z,distance_moved,velocity,intrusion_triggered,debounce_counter\n";

        pointcloud_log.open(DetectionRegion::getTestFilePath("pointcloud_data.csv"));
        pointcloud_log << "timestamp,region_id,point_index,x,y,z\n";
        log_initialized = true;
    }

    for (auto& region : regions_) {
        if (!region.isEnabled()) continue;

        std::vector<vec3> intrusionPoints;
        std::vector<size_t> intrusionPointIndices;  // 记录原始索引
        vec3 sum(0, 0, 0);

        // 统计区域内的点数，并记录原始索引
        for (size_t i = 0; i < points.size(); i++) {
            if (region.contains(points[i])) {
                intrusionPoints.push_back(points[i]);
                intrusionPointIndices.push_back(i);
                sum.x += points[i].x;
                sum.y += points[i].y;
                sum.z += points[i].z;
            }
        }

        int current_count = intrusionPoints.size();

        // 如果正在校准（Phase 1），添加样本
        if (!region.isCalibrated()) {
            region.addCalibrationSample(intrusionPoints, timestamp);

            // 发送校准进度（每秒更新一次）
            static int last_progress_second = -1;
            double elapsed = timestamp - region.getCalibrationStartTime();
            int current_second = static_cast<int>(elapsed);
            if (current_second != last_progress_second && calibration_progress_callback_) {
                int total_seconds = static_cast<int>(region.getCalibrationDuration() + region.getValidationDuration());
                calibration_progress_callback_(region.getId(), current_second, total_seconds);
                last_progress_second = current_second;
            }

            continue;  // 校准期间不检测入侵
        }

        // 如果正在验证阶段（Phase 2），继续处理但不触发入侵
        if (region.is_in_validation_phase_) {
            // 记录验证完成前的状态
            bool was_validation_complete = region.validation_complete_;

            // 处理验证期数据
            region.processDetectionWindow(intrusionPoints, timestamp);

            // 发送校准进度（Phase 2）
            static int last_validation_second = -1;
            double validation_elapsed = timestamp - region.validation_start_time_;
            int current_second = static_cast<int>(region.getCalibrationDuration() + validation_elapsed);
            if (current_second != last_validation_second && calibration_progress_callback_) {
                int total_seconds = static_cast<int>(region.getCalibrationDuration() + region.getValidationDuration());
                calibration_progress_callback_(region.getId(), current_second, total_seconds);
                last_validation_second = current_second;
            }

            // 检查验证是否刚完成（从未完成变为完成）
            if (!was_validation_complete && region.validation_complete_ && calibration_complete_callback_) {
                // 验证完成，发送校准完成消息
                calibration_complete_callback_(region.getId(), region.getBaselineCount());
            }

            continue;  // 验证期间不检测入侵
        }

        // 计算质心
        vec3 centroid(0, 0, 0);
        if (current_count > 0) {
            centroid.x = sum.x / current_count;
            centroid.y = sum.y / current_count;
            centroid.z = sum.z / current_count;
        }

        // 体素占用变化检测（使用时间窗口，和research一致）
        int changed_voxel_count = region.processDetectionWindow(intrusionPoints, timestamp);

        // 每帧更新滑动窗口（无论是否触发入侵）
        region.updateSlidingWindow(intrusionPoints, timestamp);

        // ========== 关键修复：使用滑动窗口点云计算入侵体素（更稳定） ==========
        // 获取滑动窗口点云
        std::vector<vec3> slidingPoints = region.getSlidingWindowPoints();
        const std::vector<vec3>& pointsForDBSCAN = slidingPoints.empty() ? intrusionPoints : slidingPoints;

        // 第一步：计算哪些体素是入侵体素（不在基线中）
        std::unordered_map<int64_t, int> voxel_point_counts;
        std::unordered_set<int64_t> intrusion_voxel_set;

        for (const auto& point : pointsForDBSCAN) {
            int64_t voxel_hash = region.pointToVoxelHash(point);
            voxel_point_counts[voxel_hash]++;
        }

        // 找出入侵体素（有足够点数且不在基线中）
        int voxels_with_enough_points = 0;
        int voxels_in_baseline = 0;
        for (const auto& [voxel_hash, count] : voxel_point_counts) {
            if (count >= region.min_points_per_voxel_) {
                voxels_with_enough_points++;
                if (region.baseline_voxels_.find(voxel_hash) == region.baseline_voxels_.end()) {
                    intrusion_voxel_set.insert(voxel_hash);
                } else {
                    voxels_in_baseline++;
                }
            }
        }

        // 第二步：只提取入侵体素内的点
        std::vector<vec3> intrusionVoxelPoints;
        for (const auto& point : pointsForDBSCAN) {
            int64_t voxel_hash = region.pointToVoxelHash(point);
            if (intrusion_voxel_set.find(voxel_hash) != intrusion_voxel_set.end()) {
                intrusionVoxelPoints.push_back(point);
            }
        }

        // 判断是否触发入侵：只要有入侵体素就算触发（不依赖changed_voxel_count）
        // 这样即使人站着不动，也能持续显示蓝色方框
        bool has_intrusion_voxels = !intrusion_voxel_set.empty();
        bool intrusion_triggered = has_intrusion_voxels &&
                                   !region.is_in_validation_phase_ &&
                                   region.validation_complete_;

        // 调试输出：每100帧打印一次（避免性能问题）
        static int dbscan_debug_counter = 0;
        dbscan_debug_counter++;
        if (dbscan_debug_counter % 100 == 0) {
            printf("[Frame %d] sliding_window=%zu, valid_voxels=%d, in_baseline=%d, intrusion=%zu, triggered=%d\n",
                   dbscan_debug_counter, pointsForDBSCAN.size(), voxels_with_enough_points,
                   voxels_in_baseline, intrusion_voxel_set.size(), intrusion_triggered ? 1 : 0);
        }

        // DBSCAN聚类和平面投影
        std::vector<Cluster> clusters;
        std::vector<ProjectedPoint> projections;
        if (intrusion_triggered && !intrusionVoxelPoints.empty()) {
            // 第三步：只对入侵体素内的点进行DBSCAN聚类
            clusters = region.performDBSCAN(intrusionVoxelPoints);

            // 调试输出：DBSCAN结果
            if (dbscan_debug_counter % 30 == 0) {
                printf("[DBSCAN DEBUG] Clusters after DBSCAN: %zu\n", clusters.size());
            }

            projections = region.projectToClusters(clusters);
            const float MAX_FLUX = 100.0f;  // 最大flux值（用于归一化）

            // 为每个cluster分配ID并计算体素集合
            for (size_t i = 0; i < clusters.size(); i++) {
                clusters[i].id = static_cast<int>(i);

                // 将cluster的点转换为体素集合
                for (const auto& point : clusters[i].points) {
                    int64_t voxel_hash = region.pointToVoxelHash(point);
                    clusters[i].voxels.insert(voxel_hash);
                }
            }

            // 匹配当前cluster和上一帧的cluster，计算voxel flux
            float total_intensity = 0.0f;
            for (auto& cluster : clusters) {
                // 查找最近的历史cluster（通过质心距离）
                int matched_idx = -1;
                float min_dist = region.cluster_match_distance_;

                for (size_t j = 0; j < region.prev_clusters_.size(); j++) {
                    float dx = cluster.centroid.x - region.prev_clusters_[j].centroid.x;
                    float dy = cluster.centroid.y - region.prev_clusters_[j].centroid.y;
                    float dz = cluster.centroid.z - region.prev_clusters_[j].centroid.z;
                    float dist = std::sqrt(dx*dx + dy*dy + dz*dz);
                    if (dist < min_dist) {
                        min_dist = dist;
                        matched_idx = static_cast<int>(j);
                    }
                }

                if (matched_idx >= 0) {
                    // 【关键修改】只在窗口完成时计算motion_intensity
                    // 窗口内保持上一次的值，避免周期性变化
                    if (region.detection_window_just_completed_) {
                        // 计算voxel flux = 新出现的体素 + 消失的体素
                        const auto& prev_voxels = region.prev_clusters_[matched_idx].voxels;
                        int appeared = 0, disappeared = 0;

                        for (const auto& v : cluster.voxels) {
                            if (prev_voxels.find(v) == prev_voxels.end()) {
                                appeared++;
                            }
                        }
                        for (const auto& v : prev_voxels) {
                            if (cluster.voxels.find(v) == cluster.voxels.end()) {
                                disappeared++;
                            }
                        }

                        int flux = appeared + disappeared;

                        // 噪声过滤：flux < 50 视为静止（LiDAR噪声导致的体素抖动）
                        const int NOISE_THRESHOLD = 50;
                        if (flux < NOISE_THRESHOLD) {
                            cluster.motion_intensity = 0.0f;
                        } else {
                            // 减去噪声基线后计算
                            // 使用更大的分母（200），让运动强度更合理
                            // 走两步约60-80体素变化 → 10-30%
                            // 快走约100-120体素变化 → 50-70%
                            // 跑步约150+体素变化 → 100%
                            int effective_flux = flux - NOISE_THRESHOLD;
                            cluster.motion_intensity = std::min(static_cast<float>(effective_flux) / 150.0f, 1.0f);
                        }

                        // 保存计算结果用于下一个窗口周期
                        region.last_avg_motion_intensity_ = cluster.motion_intensity;

                        // 调试输出
                        if (dbscan_debug_counter % 100 == 0) {
                            printf("[FLUX] prev=%zu, curr=%zu, flux=%d, intensity=%.1f%%\n",
                                   prev_voxels.size(), cluster.voxels.size(), flux,
                                   cluster.motion_intensity * 100.0f);
                        }
                    } else {
                        // 窗口内：使用上一次计算的值
                        cluster.motion_intensity = region.last_avg_motion_intensity_;
                    }
                } else {
                    // 新入侵者：初始运动强度设为0（而不是100%）
                    // 下一个窗口会根据实际运动计算
                    cluster.motion_intensity = 0.0f;
                    region.last_avg_motion_intensity_ = 0.0f;
                }

                total_intensity += cluster.motion_intensity;
                result.per_cluster_intensity.push_back(cluster.motion_intensity);
            }

            // 【关键修改】只在检测窗口完成时更新prev_clusters_
            // 这样每次比较的是0.5秒前的数据，而不是上一帧的数据
            // 避免因滑动窗口重叠导致flux=0的问题
            if (region.detection_window_just_completed_) {
                region.prev_clusters_ = clusters;
                if (dbscan_debug_counter % 100 == 0) {
                    printf("[PREV_CLUSTERS] Updated prev_clusters_ (window completed)\n");
                }
            }

            // 计算人均运动强度和最大运动强度
            result.cluster_count = static_cast<int>(clusters.size());
            if (result.cluster_count > 0) {
                result.avg_motion_intensity = total_intensity / result.cluster_count;
                // 计算最大运动强度
                result.max_motion_intensity = 0.0f;
                for (float intensity : result.per_cluster_intensity) {
                    if (intensity > result.max_motion_intensity) {
                        result.max_motion_intensity = intensity;
                    }
                }
            }

            // 保存cluster边界框（用于前端可视化）
            for (const auto& cluster : clusters) {
                result.cluster_bbox_mins.push_back(cluster.bbox_min);
                result.cluster_bbox_maxs.push_back(cluster.bbox_max);
            }

            // 更新整体运动强度（使用人均值）
            result.motion_intensity = result.avg_motion_intensity;
            result.changed_voxel_count = changed_voxel_count;
            if (dbscan_debug_counter % 100 == 0) {
                printf("[Frame %d] Intrusion triggered, clusters=%d, motion_intensity=%.3f\n",
                       dbscan_debug_counter, result.cluster_count, result.motion_intensity);
            }
        } else {
            // 没有入侵时，清空历史clusters
            if (!intrusion_triggered) {
                region.prev_clusters_.clear();
            }
            result.motion_intensity = 0.0f;
            result.changed_voxel_count = changed_voxel_count;
            if (dbscan_debug_counter % 100 == 0) {
                printf("[Frame %d] No intrusion, motion_intensity=0\n", dbscan_debug_counter);
            }
        }

        // 更新历史质心（用于日志记录）
        float distance_moved = 0.0f;
        float velocity = 0.0f;
        if (region.has_last_centroid_ && current_count > 0) {
            float dx = centroid.x - region.last_centroid_.x;
            float dy = centroid.y - region.last_centroid_.y;
            float dz = centroid.z - region.last_centroid_.z;
            distance_moved = std::sqrt(dx*dx + dy*dy + dz*dz);
            double dt = timestamp - region.last_centroid_time_;
            if (dt > 0.001) {
                velocity = distance_moved / dt;
            }
        }

        if (current_count > 0) {
            region.last_centroid_ = centroid;
            region.last_centroid_time_ = timestamp;
            region.has_last_centroid_ = true;
        }

        // 记录调试数据（每帧都记录）- 仅在Debug模式下
        if (ENABLE_DEBUG_LOGGING && region.isCalibrated()) {
            debug_log << std::fixed << std::setprecision(3) << timestamp << ","
                      << region.getId() << ","
                      << current_count << ","
                      << region.getBaselineCount() << ","
                      << changed_voxel_count << ","
                      << clusters.size() << ","
                      << projections.size() << ","
                      << std::setprecision(4) << centroid.x << ","
                      << centroid.y << ","
                      << centroid.z << ","
                      << distance_moved << ","
                      << velocity << ","
                      << (intrusion_triggered ? 1 : 0) << ","
                      << region.debounce_counter_ << "\n";
            debug_log.flush();

            // 记录点云数据（每帧所有点）
            for (size_t i = 0; i < intrusionPoints.size(); i++) {
                pointcloud_log << std::fixed << std::setprecision(3) << timestamp << ","
                              << region.getId() << ","
                              << i << ","
                              << std::setprecision(4) << intrusionPoints[i].x << ","
                              << intrusionPoints[i].y << ","
                              << intrusionPoints[i].z << "\n";
            }
            pointcloud_log.flush();
        }

        // 综合判断
        bool intrusion_detected = intrusion_triggered;

        if (intrusion_detected) {
            region.debounce_counter_++;
        } else {
            region.debounce_counter_ = 0;
        }

        // 滑动窗口已在前面更新，这里不需要再更新

        // 防抖动：需要连续3帧检测到入侵
        if (region.debounce_counter_ >= region.debounce_threshold_) {
            // 使用滑动窗口点云进行入侵体素识别
            std::vector<vec3> slidingPoints = region.getSlidingWindowPoints();

            // 如果滑动窗口为空，使用当前帧点云作为后备
            const std::vector<vec3>& pointsForVoxel =
                slidingPoints.empty() ? intrusionPoints : slidingPoints;

            // 标记入侵点（在入侵体素内的点）
            std::unordered_set<int64_t> intrusion_voxels;
            std::unordered_map<int64_t, int> voxel_point_counts;
            std::unordered_map<int64_t, vec3> voxel_centers;  // 体素中心点（用于投影）

            // 统计每个体素内的点数，并计算体素中心
            for (const auto& point : pointsForVoxel) {
                int64_t voxel_hash = region.pointToVoxelHash(point);
                voxel_point_counts[voxel_hash]++;
                // 累加点坐标用于计算中心
                if (voxel_centers.find(voxel_hash) == voxel_centers.end()) {
                    voxel_centers[voxel_hash] = point;
                } else {
                    voxel_centers[voxel_hash].x += point.x;
                    voxel_centers[voxel_hash].y += point.y;
                    voxel_centers[voxel_hash].z += point.z;
                }
            }

            // 计算体素中心的平均值，并找出入侵体素
            for (auto& [voxel_hash, center] : voxel_centers) {
                int count = voxel_point_counts[voxel_hash];
                center.x /= count;
                center.y /= count;
                center.z /= count;

                // 检查是否为入侵体素
                if (count >= region.min_points_per_voxel_) {
                    if (region.baseline_voxels_.find(voxel_hash) == region.baseline_voxels_.end()) {
                        intrusion_voxels.insert(voxel_hash);
                    }
                }
            }

            // 标记当前帧在入侵体素内的点（用于前端高亮显示）
            for (size_t i = 0; i < intrusionPoints.size(); i++) {
                int64_t voxel_hash = region.pointToVoxelHash(intrusionPoints[i]);
                if (intrusion_voxels.find(voxel_hash) != intrusion_voxels.end()) {
                    result.intrusion_indices.insert(intrusionPointIndices[i]);
                }
            }

            // 使用体素中心计算投影点（大幅减少计算量）
            // 之前：对每个点计算投影（16000点 × 486三角形 = 7,776,000次）
            // 现在：对每个入侵体素中心计算投影（~100体素 × 486三角形 = 48,600次）
            int projection_found = 0;
            int projection_not_found = 0;
            for (int64_t voxel_hash : intrusion_voxels) {
                const vec3& center = voxel_centers[voxel_hash];
                vec3 projection;
                if (region.getProjection(center, projection)) {
                    result.projection_points.push_back(projection);
                    projection_found++;
                } else {
                    projection_not_found++;
                }
            }

            // 调试输出
            static int proj_debug_counter = 0;
            proj_debug_counter++;
            if (proj_debug_counter % 30 == 0) {
                printf("[PROJECTION] SlidingWindow=%zu, IntrVoxels=%zu, Projected=%d, NotFound=%d\n",
                       pointsForVoxel.size(), intrusion_voxels.size(),
                       projection_found, projection_not_found);

                // 输出前5个投影点的坐标，检查是否都聚集在一起
                if (!result.projection_points.empty()) {
                    printf("[PROJECTION] First %zu projection points:\n", std::min(result.projection_points.size(), (size_t)5));
                    for (size_t i = 0; i < std::min(result.projection_points.size(), (size_t)5); i++) {
                        const auto& p = result.projection_points[i];
                        printf("  [%zu] (%.3f, %.3f, %.3f)\n", i, p.x, p.y, p.z);
                    }
                    // 计算投影点的范围
                    float min_x = result.projection_points[0].x, max_x = result.projection_points[0].x;
                    float min_y = result.projection_points[0].y, max_y = result.projection_points[0].y;
                    float min_z = result.projection_points[0].z, max_z = result.projection_points[0].z;
                    for (const auto& p : result.projection_points) {
                        min_x = std::min(min_x, p.x); max_x = std::max(max_x, p.x);
                        min_y = std::min(min_y, p.y); max_y = std::max(max_y, p.y);
                        min_z = std::min(min_z, p.z); max_z = std::max(max_z, p.z);
                    }
                    printf("[PROJECTION] Range: X[%.3f,%.3f], Y[%.3f,%.3f], Z[%.3f,%.3f]\n",
                           min_x, max_x, min_y, max_y, min_z, max_z);
                }
            }

            // 连续事件跟踪
            if (!region.has_ongoing_event_) {
                // 开始新事件
                region.has_ongoing_event_ = true;
                region.event_start_time_ = timestamp;

                region.ongoing_event_ = IntrusionEvent{
                    region.getId(),
                    region.getName(),
                    clusters,
                    projections,
                    intrusionPoints,
                    timestamp,
                    timestamp,  // start_time
                    0.0,        // duration
                    current_count,
                    true        // is_ongoing
                };

                printf("🚨 INTRUSION START '%s': %d points, %d changed voxels\n",
                       region.getName().c_str(), current_count, changed_voxel_count);
            } else {
                // 更新现有事件
                region.ongoing_event_.timestamp = timestamp;
                region.ongoing_event_.duration = timestamp - region.event_start_time_;
                region.ongoing_event_.clusters = clusters;
                region.ongoing_event_.projections = projections;
                region.ongoing_event_.intrusion_points = intrusionPoints;
                region.ongoing_event_.total_point_count = current_count;
            }

            // 每0.5秒报告一次
            double time_since_last = timestamp - region.last_alert_time_;
            if (time_since_last >= region.cooldown_period_) {
                result.events.push_back(region.ongoing_event_);
                region.last_alert_time_ = timestamp;
            }
        } else {
            // 入侵结束
            if (region.has_ongoing_event_) {
                // 结束事件
                region.ongoing_event_.is_ongoing = false;
                region.ongoing_event_.duration = timestamp - region.event_start_time_;
                result.events.push_back(region.ongoing_event_);

                printf("✅ INTRUSION END '%s': duration=%.1fs\n",
                       region.getName().c_str(), region.ongoing_event_.duration);

                region.has_ongoing_event_ = false;
            }
        }
    }

    return result;
}

// 检查是否所有区域都已校准完成
bool IntrusionDetector::allRegionsCalibrated() const {
    std::lock_guard<std::recursive_mutex> lock(regions_mutex_);
    if (regions_.empty()) return false;
    for (const auto& region : regions_) {
        if (!region.hasValidCalibration()) {
            return false;
        }
    }
    return true;
}

// 序列化所有区域的校准数据
json IntrusionDetector::calibrationDataToJson() const {
    std::lock_guard<std::recursive_mutex> lock(regions_mutex_);
    json j;
    j["version"] = 1;
    j["timestamp"] = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();

    json regions_data = json::array();
    for (const auto& region : regions_) {
        if (region.hasValidCalibration()) {
            regions_data.push_back(region.calibrationToJson());
        }
    }
    j["regions"] = regions_data;

    return j;
}

// 加载校准数据到对应区域
void IntrusionDetector::loadCalibrationData(const json& j) {
    std::lock_guard<std::recursive_mutex> lock(regions_mutex_);
    if (!j.contains("regions")) {
        std::cout << "[IntrusionDetector] No 'regions' in calibration data" << std::endl;
        return;
    }

    std::cout << "[IntrusionDetector] Loading calibration for " << j["regions"].size() << " regions" << std::endl;
    std::cout << "[IntrusionDetector] Current detector has " << regions_.size() << " regions" << std::endl;

    for (const auto& region_data : j["regions"]) {
        std::string region_id = region_data["region_id"];
        std::cout << "[IntrusionDetector] Looking for region: " << region_id << std::endl;

        bool found = false;
        // 查找对应的区域
        for (auto& region : regions_) {
            std::cout << "[IntrusionDetector]   Checking against: " << region.getId() << std::endl;
            if (region.getId() == region_id) {
                region.loadCalibrationFromJson(region_data);
                found = true;
                break;
            }
        }

        if (!found) {
            std::cout << "[IntrusionDetector] WARNING: Region not found: " << region_id << std::endl;
        }
    }
}
