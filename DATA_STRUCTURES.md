# 数据结构设计文档

本文档记录所有关键数据结构，用于复盘和调试。

## 1. 点云聚类相关

### Cluster（聚类）

**用途**：表示一个独立的入侵物体

**C++定义**：
```cpp
struct Cluster {
    std::vector<vec3> points;  // 聚类中的所有点
    vec3 centroid;             // 质心（平均位置）
    vec3 bbox_min;             // 包围盒最小点
    vec3 bbox_max;             // 包围盒最大点
    int point_count;           // 点数量
};
```

**TypeScript定义**：
```typescript
export interface Cluster {
  points: Point3D[];
  centroid: Point3D;
  bbox_min: Point3D;
  bbox_max: Point3D;
  point_count: number;
}
```

**示例数据**：
```json
{
  "centroid": {"x": 1.2, "y": 0.5, "z": 0.3},
  "bbox_min": {"x": 1.0, "y": 0.3, "z": 0.1},
  "bbox_max": {"x": 1.4, "y": 0.7, "z": 0.5},
  "point_count": 30
}
```

### DBSCANConfig（DBSCAN配置）

**用途**：控制聚类算法的参数

**C++定义**：
```cpp
struct DBSCANConfig {
    float epsilon;      // 邻域半径（米），建议0.15-0.3
    int minPoints;      // 最小点数，建议3-5
};
```

**TypeScript定义**：
```typescript
export interface DBSCANConfig {
  epsilon: number;      // 邻域半径（米）
  minPoints: number;    // 最小点数
}
```

**默认值**：
```json
{
  "epsilon": 0.2,
  "minPoints": 3
}
```

**参数说明**：
- `epsilon = 0.15m`：严格模式，手和手臂可能分成两个聚类
- `epsilon = 0.2m`：平衡模式（推荐）
- `epsilon = 0.3m`：宽松模式，整个身体算一个聚类
- `minPoints = 3`：敏感模式，小物体也能识别
- `minPoints = 5`：稳定模式，过滤小噪声

## 2. 交互面投影相关

### InteractionPlane（交互面）

**用途**：定义用户交互的平面（墙面、地面等）

**C++定义**：
```cpp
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
```

**TypeScript定义**：
```typescript
export interface InteractionPlane {
  id: string;
  name: string;
  origin: Point3D;      // 平面原点
  u_axis: Point3D;      // U轴向量
  v_axis: Point3D;      // V轴向量
  normal: Point3D;      // 法向量
  width: number;        // 宽度（米）
  height: number;       // 高度（米）
}
```

**示例数据**（墙面）：
```json
{
  "id": "plane_001",
  "name": "Front Wall",
  "origin": {"x": -1.0, "y": 0.0, "z": 0.0},
  "u_axis": {"x": 1.0, "y": 0.0, "z": 0.0},
  "v_axis": {"x": 0.0, "y": 0.0, "z": 1.0},
  "normal": {"x": 0.0, "y": 1.0, "z": 0.0},
  "width": 2.0,
  "height": 2.0
}
```

**从立方体面生成**：
```
立方体定义：center (cx, cy, cz), size (sx, sy, sz)

前面 (Y+)：
  origin: (cx - sx/2, cy + sy/2, cz - sz/2)
  u_axis: (1, 0, 0)
  v_axis: (0, 0, 1)
  normal: (0, 1, 0)
  width: sx, height: sz

后面 (Y-)：
  origin: (cx - sx/2, cy - sy/2, cz - sz/2)
  u_axis: (1, 0, 0)
  v_axis: (0, 0, 1)
  normal: (0, -1, 0)
  width: sx, height: sz

左面 (X-)：
  origin: (cx - sx/2, cy - sy/2, cz - sz/2)
  u_axis: (0, 1, 0)
  v_axis: (0, 0, 1)
  normal: (-1, 0, 0)
  width: sy, height: sz

右面 (X+)：
  origin: (cx + sx/2, cy - sy/2, cz - sz/2)
  u_axis: (0, 1, 0)
  v_axis: (0, 0, 1)
  normal: (1, 0, 0)
  width: sy, height: sz

顶面 (Z+)：
  origin: (cx - sx/2, cy - sy/2, cz + sz/2)
  u_axis: (1, 0, 0)
  v_axis: (0, 1, 0)
  normal: (0, 0, 1)
  width: sx, height: sy

底面 (Z-)：
  origin: (cx - sx/2, cy - sy/2, cz - sz/2)
  u_axis: (1, 0, 0)
  v_axis: (0, 1, 0)
  normal: (0, 0, -1)
  width: sx, height: sy
```

### ProjectedPoint（投影点）

**用途**：表示入侵点在交互面上的投影位置

**C++定义**：
```cpp
struct ProjectedPoint {
    vec3 original;      // 原始3D位置（入侵点）
    vec3 projected;     // 投影后3D位置（在平面上）
    float distance;     // 投影距离（米）
    vec2 uv;            // 平面2D坐标（可选，用于纹理映射）
};
```

**TypeScript定义**：
```typescript
export interface ProjectedPoint {
  original: Point3D;
  projected: Point3D;
  distance: number;
  uv?: {u: number, v: number};
}
```

**示例数据**：
```json
{
  "original": {"x": 1.2, "y": 0.5, "z": 0.3},
  "projected": {"x": 1.2, "y": 0.0, "z": 0.3},
  "distance": 0.5,
  "uv": {"u": 0.6, "v": 0.15}
}
```

**投影算法**：
```
输入：点P, 平面(origin, normal)
输出：投影点P'

1. 计算点到平面的距离：
   d = (P - origin) · normal

2. 投影点：
   P' = P - d * normal

3. 计算UV坐标（可选）：
   local = P' - origin
   u = local · u_axis / width
   v = local · v_axis / height
```

## 3. 入侵事件相关

### IntrusionEvent（修改后）

**用途**：表示一次入侵检测事件，包含多个聚类和投影点

**C++定义**：
```cpp
struct IntrusionEvent {
    std::string region_id;
    std::string region_name;
    std::vector<Cluster> clusters;              // 多个聚类
    std::vector<ProjectedPoint> projections;    // 投影点
    double timestamp;
    int total_point_count;                      // 总点数
};
```

**TypeScript定义**：
```typescript
export interface IntrusionEvent {
  region_id: string;
  region_name: string;
  clusters: Cluster[];
  projections: ProjectedPoint[];
  timestamp: number;
  total_point_count: number;
}
```

**示例数据**（一个人的手和脚同时入侵）：
```json
{
  "region_id": "region_001",
  "region_name": "Front Area",
  "clusters": [
    {
      "centroid": {"x": 1.2, "y": 0.5, "z": 0.3},
      "point_count": 30
    },
    {
      "centroid": {"x": 0.8, "y": -0.3, "z": 0.1},
      "point_count": 20
    }
  ],
  "projections": [
    {
      "original": {"x": 1.2, "y": 0.5, "z": 0.3},
      "projected": {"x": 1.2, "y": 0.0, "z": 0.3},
      "distance": 0.5
    },
    {
      "original": {"x": 0.8, "y": -0.3, "z": 0.1},
      "projected": {"x": 0.8, "y": 0.0, "z": 0.1},
      "distance": 0.3
    }
  ],
  "timestamp": 1234567890.123,
  "total_point_count": 50
}
```

## 4. WebSocket消息格式

### 配置消息（前端 → 后端）

#### DBSCAN配置
```json
{
  "type": "dbscan_config",
  "epsilon": 0.2,
  "minPoints": 3
}
```

#### 交互面配置
```json
{
  "type": "plane_config",
  "planes": [
    {
      "id": "plane_001",
      "name": "Front Wall",
      "origin": {"x": -1.0, "y": 0.0, "z": 0.0},
      "u_axis": {"x": 1.0, "y": 0.0, "z": 0.0},
      "v_axis": {"x": 0.0, "y": 0.0, "z": 1.0},
      "normal": {"x": 0.0, "y": 1.0, "z": 0.0},
      "width": 2.0,
      "height": 2.0
    }
  ]
}
```

### 确认消息（后端 → 前端）

#### DBSCAN配置确认
```json
{
  "type": "dbscan_config_ack",
  "success": true,
  "message": "DBSCAN config updated: epsilon=0.2, minPoints=3"
}
```

#### 交互面配置确认
```json
{
  "type": "plane_config_ack",
  "success": true,
  "message": "Interaction planes updated: 1 plane(s)"
}
```

### 入侵警告（后端 → 前端）

```json
{
  "type": "intrusion_alert",
  "events": [
    {
      "region_id": "region_001",
      "region_name": "Front Area",
      "clusters": [...],
      "projections": [...],
      "timestamp": 1234567890.123,
      "total_point_count": 50
    }
  ]
}
```

## 5. 调试数据记录

### CSV日志格式（扩展）

**文件**: `intrusion_debug.csv`

**列定义**：
```
timestamp,region_id,point_count,baseline,outlier_count,
cluster_count,projection_count,
centroid_x,centroid_y,centroid_z,
distance_moved,velocity,
intrusion_triggered,debounce_counter
```

**示例行**：
```
1767627191.123,region_001,50,18,15,2,2,1.0,0.2,0.2,0.15,0.75,1,3
```

**说明**：
- `cluster_count`: 聚类数量（新增）
- `projection_count`: 投影点数量（新增）
- 其他字段保持不变

## 6. 性能指标

### 预期性能

| 操作 | 时间复杂度 | 预期耗时 | 说明 |
|------|-----------|---------|------|
| DBSCAN聚类 | O(n²) | ~0.5ms | 50个点 |
| 平面投影 | O(k) | ~0.1ms | k个聚类 |
| 总计 | - | ~1ms | 满足55Hz实时性 |

### 性能监控

在后端添加性能计时：
```cpp
auto start = std::chrono::high_resolution_clock::now();
// ... 执行DBSCAN ...
auto end = std::chrono::high_resolution_clock::now();
auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - start);
printf("DBSCAN: %.2fms\n", duration.count() / 1000.0);
```

## 7. 测试场景

### 场景1：单人单手
- 输入：30个点（手部）
- 预期：1个聚类，1个投影点

### 场景2：单人双手
- 输入：50个点（30个手1 + 20个手2）
- 预期：2个聚类，2个投影点

### 场景3：单人全身
- 输入：100个点（整个身体）
- 预期：1个聚类（epsilon=0.3），1个投影点

### 场景4：两人同时
- 输入：80个点（40个人1 + 40个人2）
- 预期：2个聚类，2个投影点

## 8. 参数调优指南

### DBSCAN参数

**epsilon（邻域半径）**：
- 测试方法：固定minPoints=3，调整epsilon从0.1到0.5
- 观察：聚类数量变化
- 目标：手和脚分开 → epsilon=0.15-0.2

**minPoints（最小点数）**：
- 测试方法：固定epsilon=0.2，调整minPoints从2到10
- 观察：噪声过滤效果
- 目标：过滤小噪声但保留真实物体 → minPoints=3-5

### 投影距离阈值

**max_projection_distance**（可选）：
- 用途：过滤距离交互面太远的投影点
- 建议值：0.5-1.0米
- 示例：观众距离墙面>1米时不显示投影

## 9. 前端UI设计

### DBSCAN参数设置面板

```
┌─────────────────────────────┐
│ DBSCAN聚类参数              │
├─────────────────────────────┤
│ 邻域半径 (epsilon)          │
│ [====|====] 0.20m           │
│ 范围: 0.10 - 0.50m          │
│                             │
│ 最小点数 (minPoints)        │
│ [====|====] 3               │
│ 范围: 2 - 10                │
│                             │
│ [应用设置]                  │
└─────────────────────────────┘
```

### 交互面选择面板

```
┌─────────────────────────────┐
│ 选择交互面                  │
├─────────────────────────────┤
│ 检测区域: Region 1          │
│                             │
│ ○ 前面 (Y+)                 │
│ ○ 后面 (Y-)                 │
│ ○ 左面 (X-)                 │
│ ○ 右面 (X+)                 │
│ ○ 顶面 (Z+)                 │
│ ○ 底面 (Z-)                 │
│                             │
│ [设置为交互面]              │
└─────────────────────────────┘
```

## 10. 版本历史

- v1.0 (2026-01-11): 初始版本，定义基础数据结构
- v1.1 (待定): 添加三角网格投影支持
- v1.2 (待定): 添加闭合体自动判断内外
