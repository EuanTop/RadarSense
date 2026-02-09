# GLB 模型入侵检测算法说明

## 概述

本系统支持导入 GLB/GLTF 3D 模型作为入侵检测区域。用户可以在前端对模型进行**移动、旋转、缩放**变换，系统会将变换后的模型数据发送给后端进行入侵检测。

## 核心算法流程

### 1. 模型加载与数据提取 (SpaceModel.tsx)

当用户导入 GLB 模型时：

1. 使用 `GLTFLoader` 加载模型
2. 遍历模型的所有 Mesh，提取顶点和面索引
3. 应用模型内部的变换矩阵（`child.matrixWorld`）到顶点
4. 将数据存储在 `modelStatus.meshData` 中

```typescript
// 提取顶点时应用模型内部变换
child.updateMatrixWorld(true)
const worldMatrix = child.matrixWorld
vertex.applyMatrix4(worldMatrix)
```

### 2. 用户变换跟踪 (App.tsx)

用户通过 TransformControls 对模型进行变换时：

1. `SpaceModel` 组件通过 `onTransformChange` 回调通知变换
2. `PointCloudViewer` 转发变换信息给 `App`
3. `App` 将变换存储在 `modelTransform` 状态中

```typescript
interface ModelTransform {
  position: { x: number; y: number; z: number };
  rotation: { x: number; y: number; z: number };
  scale: { x: number; y: number; z: number };
}
```

### 3. 发送配置时应用变换 (App.tsx)

当用户点击"发送配置"时：

1. 使用 `applyTransformToVertices()` 函数将用户变换应用到原始顶点
2. 构建变换矩阵：`matrix.compose(position, quaternion, scale)`
3. 对每个顶点应用变换：`vertex.applyMatrix4(matrix)`
4. 发送变换后的顶点数据给后端

```typescript
function applyTransformToVertices(
  vertices: number[],
  transform: ModelTransform
): number[] {
  const matrix = new THREE.Matrix4();
  const position = new THREE.Vector3(...);
  const rotation = new THREE.Euler(...);
  const scale = new THREE.Vector3(...);
  const quaternion = new THREE.Quaternion().setFromEuler(rotation);

  matrix.compose(position, quaternion, scale);

  const transformedVertices: number[] = [];
  for (let i = 0; i < vertices.length; i += 3) {
    const vertex = new THREE.Vector3(vertices[i], vertices[i + 1], vertices[i + 2]);
    vertex.applyMatrix4(matrix);
    transformedVertices.push(vertex.x, vertex.y, vertex.z);
  }

  return transformedVertices;
}
```

### 4. 后端处理 (detection_region.cpp)

后端收到 mesh 数据后：

1. 解析顶点和面索引，构建三角形列表
2. 计算包围盒（Bounding Box）
3. 预计算内部体素（`precomputeInsideVoxels()`）
   - 遍历包围盒内所有体素（15cm 网格）
   - 对每个体素中心点使用 Ray Casting 判断是否在 mesh 内部
   - 将内部体素存入哈希表
4. 检测时使用体素哈希表快速判断点是否在区域内

#### Ray Casting 算法

使用 Möller–Trumbore 算法判断点是否在封闭 mesh 内部：

1. 从点向 +X 方向发射射线
2. 计算射线与所有三角形的交点数量
3. 奇数个交点 = 点在内部，偶数个交点 = 点在外部

```cpp
bool Shape::containsRayCast(const vec3& point) const {
    vec3 rayDir = {1.0f, 0.0f, 0.0f};  // +X 方向
    int intersectionCount = 0;

    for (const auto& tri : triangles_) {
        if (rayIntersectsTriangle(point, rayDir, tri)) {
            intersectionCount++;
        }
    }

    return (intersectionCount % 2) == 1;  // 奇数 = 内部
}
```

## 关键文件

| 文件 | 作用 |
|------|------|
| `frontend/src/components/SpaceModel.tsx` | 加载 GLB 模型，提取 mesh 数据 |
| `frontend/src/components/PointCloudViewer.tsx` | 传递变换回调 |
| `frontend/src/App.tsx` | 管理变换状态，发送配置时应用变换 |
| `backend/src/detection_region.cpp` | Ray Casting 算法，体素预计算 |
| `backend/include/detection_region.h` | Shape 类定义 |

## 重要修复记录

### 2024-01: 模型变换未应用到后端

**问题**：用户在前端对 GLB 模型进行缩放、旋转、移动后，发送给后端的顶点数据仍然是原始坐标，导致检测区域与可视化不一致。

**原因**：`modelStatus.meshData` 在模型加载时就固定了，没有随用户变换更新。

**解决方案**：
1. 添加 `modelTransform` 状态跟踪用户变换
2. 在 `handleSendConfig()` 中使用 `applyTransformToVertices()` 应用变换
3. 通过 `onTransformChange` 回调链传递变换信息

## 模型要求

1. **封闭网格**：模型必须是封闭的（watertight），否则 Ray Casting 会失败
2. **材质命名**：交互面材质名需包含 "interactive"（用于未来投影功能）
3. **法线方向**：建议在 Blender 中使用 "Recalculate Outside" 确保法线一致

## 性能考虑

- 体素大小：15cm（与检测阈值一致）
- 预计算时间：取决于模型包围盒大小，约 50-60 万体素需要几秒钟
- 检测时间：O(1) 哈希表查找，非常快
