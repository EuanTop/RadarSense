#pragma once

#include <vector>
#include <memory>
#include <string>
#include <algorithm>
#include <cmath>
#include <unordered_set>
#include <mutex>
#include "nlohmann/json.hpp"

using json = nlohmann::json;

// 投影模式枚举
enum class ProjectionMode {
    NONE,              // 不投影
    RADIAL_FULL,       // 完全径向投影：射线 C→P→交互面，xyz全由交点决定
    RADIAL_HORIZONTAL, // 水平径向投影：动态圆心 Ci=(C.x, C.y, P.z)，投影点 Z = P.z
    PLANE_XOZ,         // XOZ平面投影：取X和Z坐标（俯视图）
    PLANE_XOY,         // XOY平面投影：取X和Y坐标（正视图）
    PLANE_YOZ          // YOZ平面投影：取Y和Z坐标（侧视图）
};

// 3D向量
struct vec3 {
    float x, y, z;
    
    vec3() : x(0), y(0), z(0) {}
    vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
};

// 三角形
struct Triangle {
    vec3 v0, v1, v2;
    
    Triangle(vec3 a, vec3 b, vec3 c) : v0(a), v1(b), v2(c) {}
};

// 包围盒
struct BoundingBox {
    vec3 min, max;

    bool contains(const vec3& point) const {
        return point.x >= min.x && point.x <= max.x &&
               point.y >= min.y && point.y <= max.y &&
               point.z >= min.z && point.z <= max.z;
    }
};

// 聚类（DBSCAN输出）
struct Cluster {
    std::vector<vec3> points;
    vec3 centroid;
    vec3 bbox_min;
    vec3 bbox_max;
    int point_count;

    // 运动强度相关（新增）
    int id;                                    // cluster ID（用于跟踪）
    std::unordered_set<int64_t> voxels;        // 当前帧的体素集合
    float motion_intensity;                    // 该cluster的运动强度 (0.0-1.0)

    Cluster() : point_count(0), id(-1), motion_intensity(0.0f) {}
};

// DBSCAN配置
struct DBSCANConfig {
    float epsilon;      // 邻域半径（米）
    int minPoints;      // 最小点数

    DBSCANConfig() : epsilon(0.4f), minPoints(3) {}  // epsilon增大到0.4米，避免一个人被分成多个cluster
};

// 交互面
struct InteractionPlane {
    std::string id;
    std::string name;
    vec3 origin;        // 平面原点（左下角）
    vec3 u_axis;        // U轴向量（右方向）
    vec3 v_axis;        // V轴向量（上方向）
    vec3 normal;        // 法向量（垂直于平面）
    float width;        // 宽度（米）
    float height;       // 高度（米）
};

// 投影点
struct ProjectedPoint {
    vec3 original;      // 原始3D位置
    vec3 projected;     // 投影后3D位置
    float distance;     // 投影距离（米）
};

// 体素投影数据（2D热力图）
struct VoxelProjection {
    std::string plane_id;           // 投影面ID
    std::string plane_name;         // 投影面名称
    int u_bins;                     // U方向bin数量
    int v_bins;                     // V方向bin数量
    float u_min, u_max;             // U方向范围（相对坐标）
    float v_min, v_max;             // V方向范围（相对坐标）
    std::vector<int> heatmap;       // 热力图数据（u_bins × v_bins，行优先）
    int total_voxels;               // 总投影体素数
};

// 前向声明
class IntrusionDetector;

// 入侵事件（必须在DetectionRegion之前定义，因为DetectionRegion有IntrusionEvent成员）
struct IntrusionEvent {
    std::string region_id;
    std::string region_name;
    std::vector<Cluster> clusters;              // 聚类列表
    std::vector<ProjectedPoint> projections;    // 投影点列表
    std::vector<vec3> intrusion_points;         // 入侵点列表（在入侵体素内的点）
    double timestamp;
    double start_time;                          // 事件开始时间
    double duration;                            // 持续时间（秒）
    int total_point_count;
    bool is_ongoing;                            // 是否正在进行中
};

// 入侵检测结果
struct IntrusionResult {
    std::vector<IntrusionEvent> events;         // 入侵事件列表
    std::unordered_set<size_t> intrusion_indices;  // 入侵点索引集合
    std::vector<vec3> projection_points;        // 投影点列表（与intrusion_indices对应）
    int changed_voxel_count;                    // 变化体素数量（运动强度指标）
    float motion_intensity;                     // 归一化运动强度 (0.0-1.0) - 人均

    // 新增：人数和人均运动强度
    int cluster_count;                          // 检测到的人数（cluster数量）
    float avg_motion_intensity;                 // 人均运动强度 (0.0-1.0)
    float max_motion_intensity;                 // 最大运动强度 (0.0-1.0) - 所有人中最强的
    std::vector<float> per_cluster_intensity;   // 每个cluster的运动强度

    // 新增：cluster边界框（用于前端可视化）
    std::vector<vec3> cluster_bbox_mins;        // 每个cluster的边界框最小点
    std::vector<vec3> cluster_bbox_maxs;        // 每个cluster的边界框最大点
};

// 形状类（统一三角网格表示）
class Shape {
private:
    std::vector<Triangle> triangles_;
    BoundingBox bounds_;
    std::string type_;

    // 体素化加速（用于mesh类型）
    std::unordered_set<int64_t> inside_voxels_;  // 预计算的内部体素集合
    float voxel_size_;  // 体素大小（米）
    bool use_voxel_acceleration_;  // 是否使用体素加速

    // 交互面数据（用于投影计算）
    std::vector<Triangle> interactive_triangles_;  // 交互面三角形
    std::unordered_map<int64_t, vec3> voxel_projection_table_;  // 体素->投影点映射表
    bool has_interactive_surface_;  // 是否有交互面

    // Radial投影配置
    ProjectionMode projection_mode_;  // 投影模式
    vec3 radial_center_;              // 径向投影圆心（模型原点）

    // Möller–Trumbore射线-三角形相交算法
    bool rayIntersectsTriangle(const vec3& origin, const vec3& dir,
                                const Triangle& tri) const;

    // 射线-三角形相交算法（返回t值）
    bool rayIntersectsTriangleT(const vec3& origin, const vec3& dir,
                                 const Triangle& tri, float& t) const;

    // 射线投射法检测点是否在内部（原始算法，用于预计算）
    bool containsRayCast(const vec3& point) const;

    // 点坐标转体素哈希
    int64_t pointToVoxelHash(const vec3& point) const;

    // 预计算内部体素
    void precomputeInsideVoxels();

    // 预计算体素投影表
    void precomputeVoxelProjections();

    // 计算点到三角形的最近点
    static vec3 closestPointOnTriangle(const vec3& point, const Triangle& tri);

public:
    Shape(std::string type) : type_(type), voxel_size_(0.15f), use_voxel_acceleration_(false),
                               has_interactive_surface_(false), projection_mode_(ProjectionMode::NONE),
                               radial_center_(0, 0, 0) {}

    void addTriangle(const Triangle& tri);
    void addInteractiveTriangle(const Triangle& tri);  // 添加交互面三角形
    void finalize();

    // 检测点是否在内部（使用体素加速）
    bool contains(const vec3& point) const;

    // 获取体素的投影点（如果存在）- 使用当前投影模式
    bool getVoxelProjection(const vec3& point, vec3& projection) const;

    // Radial投影配置
    void setProjectionMode(ProjectionMode mode) { projection_mode_ = mode; }
    ProjectionMode getProjectionMode() const { return projection_mode_; }
    void setRadialCenter(const vec3& center) { radial_center_ = center; }
    vec3 getRadialCenter() const { return radial_center_; }

    // Radial投影方法
    bool radialProjectFull(const vec3& point, vec3& projection) const;
    bool radialProjectHorizontal(const vec3& point, vec3& projection) const;

    std::string getType() const { return type_; }
    size_t getTriangleCount() const { return triangles_.size(); }
    size_t getInsideVoxelCount() const { return inside_voxels_.size(); }
    size_t getInteractiveTriangleCount() const { return interactive_triangles_.size(); }
    size_t getProjectionTableSize() const { return voxel_projection_table_.size(); }
    bool hasInteractiveSurface() const { return has_interactive_surface_; }
    const BoundingBox& getBounds() const { return bounds_; }  // 获取包围盒
};

// 检测区域
class DetectionRegion {
    friend class IntrusionDetector;  // 允许IntrusionDetector访问私有成员

public:
    // 防抖动和冷却（需要被IntrusionDetector访问）
    int debounce_counter_;      // 连续检测计数
    int debounce_threshold_;    // 防抖动阈值（需要连续多少帧，默认2）
    double last_alert_time_;    // 上次警报时间
    double cooldown_period_;    // 冷却时间（秒）

    // 连续事件跟踪
    bool has_ongoing_event_;    // 是否有正在进行的事件
    double event_start_time_;   // 当前事件开始时间
    IntrusionEvent ongoing_event_;  // 当前正在进行的事件

    // 速度检测（方案3）
    vec3 last_centroid_;        // 上一帧质心
    double last_centroid_time_; // 上一帧时间
    bool has_last_centroid_;    // 是否有历史质心
    float velocity_threshold_;  // 速度阈值（m/s）

    // 最近邻距离分析阈值（已弃用）
    float distance_threshold_;  // 距离阈值（米）
    int outlier_threshold_;     // 远离点数量阈值

    // 体素占用检测（新方法）
    float voxel_size_;          // 体素大小（米）
    int changed_voxel_threshold_; // 变化体素数量阈值
    int noise_threshold_;       // 噪点过滤阈值（hit_count < threshold的体素被过滤）
    int min_points_per_voxel_;  // 体素被认为"占用"的最小点数（过滤噪声）
    int min_neighbor_voxels_;   // 孤立体素过滤：新体素周围至少需要N个邻居体素（检测期使用）

    // 最小入侵点数过滤
    int min_intrusion_points_;  // 入侵点数量最小阈值（默认30），低于此值不触发入侵

    // Cluster跟踪（用于计算每个人的运动强度）
    std::vector<Cluster> prev_clusters_;        // 上一帧的clusters
    float cluster_match_distance_;              // cluster匹配距离阈值（米）
    int min_cluster_points_;                    // 最小cluster点数阈值，低于此值视为杂点

    // 平滑输出（避免闪烁）
    int last_cluster_count_;                    // 上一帧的cluster数量
    float last_avg_motion_intensity_;           // 上一帧的人均运动强度
    std::vector<vec3> last_cluster_bbox_mins_;  // 上一帧的cluster边界框
    std::vector<vec3> last_cluster_bbox_maxs_;
    int smooth_hold_frames_;                    // 平滑保持帧数（当前帧没检测到时保持上一帧结果的帧数）
    int smooth_counter_;                        // 平滑计数器

    // DBSCAN配置
    DBSCANConfig dbscan_config_;

    // 交互面（可选）
    std::vector<InteractionPlane> interaction_planes_;

private:
    std::string id_;
    std::string name_;
    bool enabled_;
    std::vector<std::unique_ptr<Shape>> shapes_;

    // 背景校准相关
    int baseline_point_count_;  // 基准点数（静态背景）
    bool is_calibrated_;        // 是否已校准
    double calibration_start_time_;  // 校准开始时间（秒）
    double calibration_duration_;    // 校准持续时间（秒）
    int calibration_frame_count_;    // 校准帧计数
    int calibration_sum_;       // 校准点数累加
    std::vector<vec3> baseline_points_;  // baseline点云（用于最近邻距离分析，已弃用）
    std::unordered_set<int64_t> baseline_voxels_;  // baseline体素占用集合
    std::unordered_map<int64_t, int> voxel_hit_counts_;  // 每个体素在多少个窗口中出现

    // 时间窗口相关（和research一致）
    double time_window_size_;           // 时间窗口大小（秒），默认2.0
    double current_window_start_;       // 当前窗口开始时间（校准期）
    std::unordered_set<int64_t> current_window_voxels_;  // 当前窗口内出现的体素（校准期）

    // 检测期时间窗口
    double detection_window_start_;     // 检测窗口开始时间
    std::vector<vec3> detection_window_points_;  // 检测窗口累积的点云
    int last_changed_voxel_count_;      // 上次计算的changed_voxel_count（用于窗口间的值）
    bool detection_window_just_completed_;  // 检测窗口是否刚完成（用于同步prev_clusters_更新）

    // 滑动窗口点云（用于投影计算，保持最近N秒的点云）
    struct TimestampedPoint {
        vec3 point;
        double timestamp;
    };
    std::vector<TimestampedPoint> sliding_window_points_;  // 滑动窗口点云
    double sliding_window_size_;        // 滑动窗口大小（秒），默认1.0

    // 方法3: 两阶段Baseline扩展（验证期）
    bool is_in_validation_phase_;       // 是否在验证阶段
    double validation_start_time_;      // 验证开始时间
    double validation_duration_;        // 验证持续时间（秒）
    std::unordered_map<int64_t, int> validation_voxel_appearance_;  // 验证期体素出现次数
    int validation_window_count_;       // 验证期窗口计数
    std::vector<int> validation_new_voxels_history_;  // 验证期每个窗口的new_voxels
    int dynamic_threshold_;             // 动态计算的阈值
    bool validation_complete_;          // 验证是否完成

    // 体素坐标转换
    int64_t pointToVoxelHash(const vec3& point) const;

    // 静态成员：当前测试会话的输出文件夹
    static std::string current_test_folder_;
    static std::string generateTestFolder();  // 生成带时间戳的文件夹名
    static std::string getTestFilePath(const std::string& filename);  // 获取测试文件的完整路径

public:
    DetectionRegion(std::string id, std::string name);
    
    // 移动构造和移动赋值
    DetectionRegion(DetectionRegion&& other) noexcept = default;
    DetectionRegion& operator=(DetectionRegion&& other) noexcept = default;
    
    // 禁止拷贝
    DetectionRegion(const DetectionRegion&) = delete;
    DetectionRegion& operator=(const DetectionRegion&) = delete;
    
    void addShape(std::unique_ptr<Shape> shape);
    bool contains(const vec3& point) const;
    
    // 背景校准
    void startCalibration(double duration_seconds = 5.0);  // 开始校准（默认5秒）
    void addCalibrationSample(const std::vector<vec3>& points, double timestamp);  // 添加校准样本
    bool isCalibrated() const { return is_calibrated_; }
    int getBaselineCount() const { return baseline_point_count_; }
    int getCalibrationProgress() const { return calibration_frame_count_; }  // 当前帧数
    double getCalibrationElapsed(double current_time) const { return current_time - calibration_start_time_; }  // 已用时间
    double getCalibrationStartTime() const { return calibration_start_time_; }  // 校准开始时间
    double getCalibrationDuration() const { return calibration_duration_; }  // 校准持续时间
    double getValidationDuration() const { return validation_duration_; }  // 验证持续时间

    // 检测逻辑：最近邻距离分析（已弃用）
    int countOutliers(const std::vector<vec3>& points) const;  // 统计远离点数量

    // 检测逻辑：体素占用变化（新方法）
    int countChangedVoxels(const std::vector<vec3>& points) const;  // 统计变化体素数量

    // 检测逻辑：时间窗口累积检测（和research一致）
    int processDetectionWindow(const std::vector<vec3>& points, double timestamp);  // 处理检测窗口，返回changed_voxel_count

    // DBSCAN聚类
    std::vector<Cluster> performDBSCAN(const std::vector<vec3>& points) const;

    // 平面投影
    std::vector<ProjectedPoint> projectToClusters(const std::vector<Cluster>& clusters) const;

    // 配置管理
    void setDBSCANConfig(const DBSCANConfig& config) { dbscan_config_ = config; }
    DBSCANConfig getDBSCANConfig() const { return dbscan_config_; }
    void setInteractionPlanes(const std::vector<InteractionPlane>& planes) { interaction_planes_ = planes; }
    std::vector<InteractionPlane> getInteractionPlanes() const { return interaction_planes_; }

    // 设置阈值
    void setThreshold(float distance, int outliers) {
        distance_threshold_ = distance;
        outlier_threshold_ = outliers;
    }

    // 设置孤立体素过滤阈值
    void setMinNeighborVoxels(int min_neighbors) {
        min_neighbor_voxels_ = min_neighbors;
    }
    int getMinNeighborVoxels() const { return min_neighbor_voxels_; }

    std::string getId() const { return id_; }
    std::string getName() const { return name_; }
    bool isEnabled() const { return enabled_; }
    void setEnabled(bool enabled) { enabled_ = enabled; }
    size_t getShapeCount() const { return shapes_.size(); }

    // 获取滑动窗口点云（用于投影计算，实时更新）
    std::vector<vec3> getSlidingWindowPoints() const {
        std::vector<vec3> points;
        points.reserve(sliding_window_points_.size());
        for (const auto& tp : sliding_window_points_) {
            points.push_back(tp.point);
        }
        return points;
    }

    // 更新滑动窗口（添加新点，移除过期点）
    void updateSlidingWindow(const std::vector<vec3>& newPoints, double timestamp);

    // 获取点的投影（如果有交互面）
    bool getProjection(const vec3& point, vec3& projection) const {
        for (const auto& shape : shapes_) {
            if (shape->getVoxelProjection(point, projection)) {
                return true;
            }
        }
        return false;
    }

    // 设置投影模式（应用到所有shape）
    void setProjectionMode(ProjectionMode mode) {
        for (auto& shape : shapes_) {
            shape->setProjectionMode(mode);
        }
    }

    // 设置径向投影圆心（应用到所有shape）
    void setRadialCenter(const vec3& center) {
        for (auto& shape : shapes_) {
            shape->setRadialCenter(center);
        }
    }

    // 序列化校准数据（用于持久化）
    json calibrationToJson() const;
    // 从JSON恢复校准数据
    void loadCalibrationFromJson(const json& j);
    // 检查是否有有效的校准数据
    bool hasValidCalibration() const { return is_calibrated_ && validation_complete_; }

    json toJson() const;
};

// 形状工厂
class ShapeFactory {
public:
    // 创建立方体（12个三角形）
    static std::unique_ptr<Shape> createBox(vec3 center, vec3 size);
    
    // 从JSON创建
    static std::unique_ptr<Shape> createFromJson(const json& j);
};

// 入侵检测器
class IntrusionDetector {
private:
    std::vector<DetectionRegion> regions_;
    mutable std::recursive_mutex regions_mutex_;  // 使用递归互斥锁避免死锁
    std::function<void(const std::string&, int, int)> calibration_progress_callback_;
    std::function<void(const std::string&, int)> calibration_complete_callback_;

public:
    void setRegions(std::vector<DetectionRegion>&& regions);  // 使用移动语义
    void addRegion(DetectionRegion&& region);
    void clearRegions();

    // 更新配置
    void updateDBSCANConfig(const std::string& region_id, const DBSCANConfig& config);
    void updateInteractionPlanes(const std::string& region_id, const std::vector<InteractionPlane>& planes);
    void updateProjectionConfig(const std::string& region_id, ProjectionMode mode, const vec3& radialCenter);

    // 设置校准回调
    void setCalibrationProgressCallback(std::function<void(const std::string&, int, int)> callback) {
        calibration_progress_callback_ = callback;
    }
    void setCalibrationCompleteCallback(std::function<void(const std::string&, int)> callback) {
        calibration_complete_callback_ = callback;
    }
    
    // 检测点云入侵，返回入侵事件列表和入侵点索引
    IntrusionResult checkIntrusion(
        const std::vector<vec3>& points,
        double timestamp);

    size_t getRegionCount() const {
        std::lock_guard<std::recursive_mutex> lock(regions_mutex_);
        return regions_.size();
    }

    // 获取区域列表（用于持久化）- 注意：调用者需要确保线程安全
    const std::vector<DetectionRegion>& getRegions() const { return regions_; }
    std::vector<DetectionRegion>& getRegions() { return regions_; }

    // 检查是否所有区域都已校准完成
    bool allRegionsCalibrated() const;

    // 序列化所有区域的校准数据
    json calibrationDataToJson() const;
    // 加载校准数据到对应区域
    void loadCalibrationData(const json& j);
};
