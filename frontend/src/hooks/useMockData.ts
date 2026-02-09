import { useState, useEffect, useCallback, useRef } from 'react';
import type { PointCloudMessage, Statistics } from '../types/lidar';
import type { ProjectionMode, DetectionRegion } from '../types/detection';

// 模拟场景类型
export type MockScenario =
  | 'empty'       // 空场景（校准用）
  | 'walking'     // 单人行走
  | 'multiple'    // 多人场景
  | 'loitering'   // 徘徊（来回走动）
  | 'searching'   // 搜索（四处查看）
  | 'waiting'     // 等待（原地站立）
  | 'suspicious'  // 可疑（多次进出）
  | 'meeting';    // 会面（两人相遇后一起离开）

// 模拟后端状态（模拟真实后端的校准和检测状态）
export interface MockBackendState {
  isCalibrating: boolean;
  calibrationProgress: { current: number; total: number };
  isDetecting: boolean;  // 校准完成后才为 true
}

interface MockDataConfig {
  fps: number;
  scenario: MockScenario;
  noiseLevel: number;
  projectionMode?: ProjectionMode;
  regions?: DetectionRegion[];
  // 注意：移除了 isDetecting，由内部 backendState 管理
}

// 生成高斯噪声
function gaussianNoise(mean: number, stdDev: number): number {
  const u1 = Math.random();
  const u2 = Math.random();
  const z0 = Math.sqrt(-2.0 * Math.log(u1)) * Math.cos(2.0 * Math.PI * u2);
  return z0 * stdDev + mean;
}

// 生成背景点云（模拟墙壁、地面等静态环境）
function generateBackgroundPoints(): { positions: Float32Array; intensities: Float32Array } {
  const points: number[] = [];
  const intensities: number[] = [];

  // 地面 (y = 0 平面)
  for (let x = -3; x <= 3; x += 0.15) {
    for (let z = -3; z <= 3; z += 0.15) {
      if (Math.random() > 0.3) {
        points.push(x + gaussianNoise(0, 0.02), gaussianNoise(0, 0.01), z + gaussianNoise(0, 0.02));
        intensities.push(0.3 + Math.random() * 0.2);
      }
    }
  }

  // 后墙 (z = 3)
  for (let x = -3; x <= 3; x += 0.1) {
    for (let y = 0; y <= 2.5; y += 0.1) {
      if (Math.random() > 0.4) {
        points.push(x + gaussianNoise(0, 0.02), y + gaussianNoise(0, 0.02), 3 + gaussianNoise(0, 0.01));
        intensities.push(0.4 + Math.random() * 0.3);
      }
    }
  }

  // 左墙 (x = -3)
  for (let z = -3; z <= 3; z += 0.1) {
    for (let y = 0; y <= 2.5; y += 0.1) {
      if (Math.random() > 0.5) {
        points.push(-3 + gaussianNoise(0, 0.01), y + gaussianNoise(0, 0.02), z + gaussianNoise(0, 0.02));
        intensities.push(0.35 + Math.random() * 0.25);
      }
    }
  }

  return {
    positions: new Float32Array(points),
    intensities: new Float32Array(intensities)
  };
}

// 生成人形点云（带手臂和腿）
function generatePersonPoints(
  centerX: number,
  centerY: number,
  centerZ: number,
  height: number = 1.7,
  walkPhase: number = 0
): { positions: number[]; intensities: number[] } {
  const points: number[] = [];
  const intensities: number[] = [];

  const bodyRadius = 0.18;
  const bodyHeight = height * 0.4;
  const legLength = height * 0.45;
  const armLength = height * 0.35;
  const limbRadius = 0.06;

  const legSwing = Math.sin(walkPhase) * 0.4;

  // 左腿
  const leftLegOffsetX = -0.1;
  const leftLegAngle = legSwing;
  for (let h = 0; h < legLength; h += 0.06) {
    for (let angle = 0; angle < Math.PI * 2; angle += 0.5) {
      const r = limbRadius + gaussianNoise(0, 0.015);
      const legX = centerX + leftLegOffsetX + Math.sin(leftLegAngle) * h;
      const legY = centerY + legLength - h * Math.cos(leftLegAngle);
      points.push(
        legX + r * Math.cos(angle) + gaussianNoise(0, 0.01),
        legY + gaussianNoise(0, 0.01),
        centerZ + r * Math.sin(angle) + gaussianNoise(0, 0.01)
      );
      intensities.push(0.5 + Math.random() * 0.3);
    }
  }

  // 右腿
  const rightLegOffsetX = 0.1;
  const rightLegAngle = -legSwing;
  for (let h = 0; h < legLength; h += 0.06) {
    for (let angle = 0; angle < Math.PI * 2; angle += 0.5) {
      const r = limbRadius + gaussianNoise(0, 0.015);
      const legX = centerX + rightLegOffsetX + Math.sin(rightLegAngle) * h;
      const legY = centerY + legLength - h * Math.cos(rightLegAngle);
      points.push(
        legX + r * Math.cos(angle) + gaussianNoise(0, 0.01),
        legY + gaussianNoise(0, 0.01),
        centerZ + r * Math.sin(angle) + gaussianNoise(0, 0.01)
      );
      intensities.push(0.5 + Math.random() * 0.3);
    }
  }

  // 躯干
  const torsoBaseY = centerY + legLength;
  for (let angle = 0; angle < Math.PI * 2; angle += 0.3) {
    for (let h = 0; h < bodyHeight; h += 0.07) {
      const r = bodyRadius + gaussianNoise(0, 0.025);
      points.push(
        centerX + r * Math.cos(angle) + gaussianNoise(0, 0.015),
        torsoBaseY + h,
        centerZ + r * Math.sin(angle) + gaussianNoise(0, 0.015)
      );
      intensities.push(0.6 + Math.random() * 0.3);
    }
  }

  const shoulderY = torsoBaseY + bodyHeight * 0.9;
  const armSwing = -legSwing * 0.6;

  // 左手臂
  const leftArmOffsetX = -bodyRadius - 0.05;
  const leftArmAngle = armSwing + 0.2;
  for (let h = 0; h < armLength; h += 0.05) {
    for (let angle = 0; angle < Math.PI * 2; angle += 0.6) {
      const r = limbRadius * 0.9 + gaussianNoise(0, 0.012);
      const armX = centerX + leftArmOffsetX;
      const armY = shoulderY - h * Math.cos(leftArmAngle);
      const armZ = centerZ + Math.sin(leftArmAngle) * h;
      points.push(
        armX + r * Math.cos(angle) + gaussianNoise(0, 0.01),
        armY + gaussianNoise(0, 0.01),
        armZ + r * Math.sin(angle) + gaussianNoise(0, 0.01)
      );
      intensities.push(0.55 + Math.random() * 0.25);
    }
  }

  // 右手臂
  const rightArmOffsetX = bodyRadius + 0.05;
  const rightArmAngle = -armSwing + 0.2;
  for (let h = 0; h < armLength; h += 0.05) {
    for (let angle = 0; angle < Math.PI * 2; angle += 0.6) {
      const r = limbRadius * 0.9 + gaussianNoise(0, 0.012);
      const armX = centerX + rightArmOffsetX;
      const armY = shoulderY - h * Math.cos(rightArmAngle);
      const armZ = centerZ + Math.sin(rightArmAngle) * h;
      points.push(
        armX + r * Math.cos(angle) + gaussianNoise(0, 0.01),
        armY + gaussianNoise(0, 0.01),
        armZ + r * Math.sin(angle) + gaussianNoise(0, 0.01)
      );
      intensities.push(0.55 + Math.random() * 0.25);
    }
  }

  // 头部
  const headRadius = 0.11;
  const headY = torsoBaseY + bodyHeight + headRadius + 0.05;
  for (let phi = 0; phi < Math.PI; phi += 0.35) {
    for (let theta = 0; theta < Math.PI * 2; theta += 0.35) {
      const r = headRadius + gaussianNoise(0, 0.015);
      points.push(
        centerX + r * Math.sin(phi) * Math.cos(theta) + gaussianNoise(0, 0.01),
        headY + r * Math.cos(phi),
        centerZ + r * Math.sin(phi) * Math.sin(theta) + gaussianNoise(0, 0.01)
      );
      intensities.push(0.7 + Math.random() * 0.2);
    }
  }

  return { positions: points, intensities };
}

// 行走路径
function getWalkingPosition(time: number, personIndex: number): { x: number; z: number } {
  const speed = 0.5;
  const paths = [
    (t: number) => ({ x: -2 + (t * speed) % 4, z: 1 + Math.sin(t * 2) * 0.3 }),
    (t: number) => ({ x: 2 - (t * speed) % 4, z: -0.5 + Math.cos(t * 1.5) * 0.2 }),
    (t: number) => ({ x: 1.5 * Math.cos(t * 0.3), z: 1.5 * Math.sin(t * 0.3) }),
  ];
  return paths[personIndex % paths.length](time);
}

// 徘徊行为
function getLoiteringPosition(time: number): { x: number; z: number; phase: number } {
  const centerX = 0;
  const centerZ = 0.5;
  const range = 1.2;
  const x = centerX + Math.sin(time * 0.8) * range;
  const z = centerZ + Math.cos(time * 0.5) * 0.3;
  const phase = time * 3;
  return { x, z, phase };
}

// 搜索行为
function getSearchingPosition(time: number): { x: number; z: number; phase: number; isMoving: boolean } {
  const cycleTime = time % 5;
  const isMoving = cycleTime < 3;
  const baseX = Math.sin(time * 0.3) * 1.5;
  const baseZ = Math.cos(time * 0.2) * 1.5;

  if (isMoving) {
    return { x: baseX, z: baseZ, phase: time * 4, isMoving: true };
  } else {
    const stopTime = Math.floor(time / 5) * 5 + 3;
    return {
      x: Math.sin(stopTime * 0.3) * 1.5,
      z: Math.cos(stopTime * 0.2) * 1.5,
      phase: 0,
      isMoving: false
    };
  }
}

// 等待行为
function getWaitingPosition(time: number): { x: number; z: number; phase: number } {
  const centerX = 0.5;
  const centerZ = 1.0;
  const x = centerX + Math.sin(time * 0.5) * 0.1;
  const z = centerZ + Math.cos(time * 0.3) * 0.05;
  const phase = Math.sin(time * 0.2) * 0.3;
  return { x, z, phase };
}

// 可疑行为
function getSuspiciousPosition(time: number): { x: number; z: number; phase: number; isVisible: boolean; entryCount: number } {
  const cycleTime = time % 15;
  const entryCount = Math.floor(time / 15) + 1;

  if (cycleTime < 5) {
    const progress = cycleTime / 5;
    return { x: -2.5 + progress * 2.5, z: 0, phase: time * 4, isVisible: true, entryCount };
  } else if (cycleTime < 10) {
    const stayTime = cycleTime - 5;
    return {
      x: Math.sin(stayTime * 1.5) * 0.5,
      z: Math.cos(stayTime * 1.2) * 0.3,
      phase: time * 2,
      isVisible: true,
      entryCount
    };
  } else {
    const progress = (cycleTime - 10) / 5;
    return { x: progress * 2.5, z: 0, phase: time * 4, isVisible: progress < 0.9, entryCount };
  }
}

/**
 * 会面场景 (Meeting Scenario)
 *
 * 完整周期 (30秒):
 * 0-8s:   人A从左侧进入，开始来回踱步
 * 8-14s:  人B从右侧进入，走到中间停下
 * 14-20s: 人A继续踱步，人B等待
 * 20-25s: 人A走向人B，两人汇合
 * 25-30s: AB一起向右侧离开
 *
 * 这个场景测试 AI 的能力：
 * 1. 识别多目标的独立行为
 * 2. 推断"等待"和"会面"的意图
 * 3. 识别"同步移动"表示同行关系
 * 4. 区分"陌生人"和"熟人/同伴"
 */
interface MeetingPersonState {
  x: number;
  z: number;
  phase: number;
  isVisible: boolean;
  id: string;
}

function getMeetingPositions(time: number): MeetingPersonState[] {
  const CYCLE_DURATION = 30;
  const cycleTime = time % CYCLE_DURATION;
  const persons: MeetingPersonState[] = [];

  // ========== 人A的行为 ==========
  // 0-8s: 从左侧进入，开始踱步
  // 8-20s: 继续踱步
  // 20-25s: 走向人B
  // 25-30s: 和B一起离开

  let personA: MeetingPersonState = { x: 0, z: 0, phase: 0, isVisible: false, id: 'A' };

  if (cycleTime < 2) {
    // 进入阶段
    const progress = cycleTime / 2;
    personA = {
      x: -2.5 + progress * 1.5,  // 从左侧进入
      z: 0.5,
      phase: time * 4,
      isVisible: true,
      id: 'A'
    };
  } else if (cycleTime < 20) {
    // 踱步阶段 (来回走动)
    const paceTime = cycleTime - 2;
    const paceX = Math.sin(paceTime * 0.8) * 1.0;  // 左右踱步范围
    const paceZ = 0.5 + Math.sin(paceTime * 0.5) * 0.3;  // 轻微前后移动
    personA = {
      x: -1.0 + paceX,
      z: paceZ,
      phase: time * 3,
      isVisible: true,
      id: 'A'
    };
  } else if (cycleTime < 25) {
    // 走向人B（汇合）
    const progress = (cycleTime - 20) / 5;
    const startX = -1.0 + Math.sin(18 * 0.8) * 1.0;  // 踱步结束位置
    const targetX = 0.0;  // 汇合点（A的位置）
    const startZ = 0.5;
    const targetZ = 0.7;  // 汇合点（A的位置）
    personA = {
      x: startX + (targetX - startX) * progress,
      z: startZ + (targetZ - startZ) * progress,
      phase: time * 2,
      isVisible: true,
      id: 'A'
    };
  } else {
    // 和B一起离开（并排走，A在左侧）
    const progress = (cycleTime - 25) / 5;
    personA = {
      x: 0.0 + progress * 2.5,  // 向右离开，稍微靠左
      z: 0.7,                    // 并排位置
      phase: time * 4,
      isVisible: progress < 0.9,
      id: 'A'
    };
  }

  if (personA.isVisible) {
    persons.push(personA);
  }

  // ========== 人B的行为 ==========
  // 0-8s: 不可见
  // 8-14s: 从右侧进入，走到中间
  // 14-25s: 原地等待（轻微移动）
  // 25-30s: 和A一起离开

  let personB: MeetingPersonState = { x: 0, z: 0, phase: 0, isVisible: false, id: 'B' };

  if (cycleTime >= 8 && cycleTime < 14) {
    // 从右侧进入
    const progress = (cycleTime - 8) / 6;
    personB = {
      x: 2.5 - progress * 2.2,  // 从右侧进入到中间偏右
      z: 1.5 - progress * 0.5,  // 从后方进入
      phase: time * 4,
      isVisible: true,
      id: 'B'
    };
  } else if (cycleTime >= 14 && cycleTime < 25) {
    // 等待阶段（轻微移动表示站立）
    const waitTime = cycleTime - 14;
    personB = {
      x: 0.5 + Math.sin(waitTime * 0.3) * 0.1,  // 轻微左右晃动
      z: 1.0 + Math.cos(waitTime * 0.2) * 0.05,  // 轻微前后晃动
      phase: Math.sin(waitTime * 0.5) * 0.2,  // 几乎静止
      isVisible: true,
      id: 'B'
    };
  } else if (cycleTime >= 25) {
    // 和A一起离开（并排走，B在右侧）
    const progress = (cycleTime - 25) / 5;
    personB = {
      x: 0.5 + progress * 2.5,  // 向右离开，稍微靠右
      z: 1.0,                    // 并排位置，比A稍后
      phase: time * 4,
      isVisible: progress < 0.9,
      id: 'B'
    };
  }

  if (personB.isVisible) {
    persons.push(personB);
  }

  return persons;
}

// 计算边界框（只包含在检测区域内的点）
function calculateBboxFromPointsInRegion(
  positions: number[],
  startIdx: number,
  endIdx: number,
  regions: DetectionRegion[]
): {
  minX: number; minY: number; minZ: number;
  maxX: number; maxY: number; maxZ: number;
  pointCount: number;
} | null {
  if (startIdx >= endIdx) return null;

  let minX = Infinity, minY = Infinity, minZ = Infinity;
  let maxX = -Infinity, maxY = -Infinity, maxZ = -Infinity;
  let pointCount = 0;

  for (let i = startIdx; i < endIdx; i += 3) {
    const x = positions[i];
    const y = positions[i + 1];
    const z = positions[i + 2];

    // 只计算在检测区域内的点
    if (!isPointInRegions(x, y, z, regions)) continue;

    pointCount++;
    if (x < minX) minX = x;
    if (x > maxX) maxX = x;
    if (y < minY) minY = y;
    if (y > maxY) maxY = y;
    if (z < minZ) minZ = z;
    if (z > maxZ) maxZ = z;
  }

  // 如果没有点在区域内，返回 null
  if (pointCount === 0) return null;

  return { minX, minY, minZ, maxX, maxY, maxZ, pointCount };
}

// 判断点是否在检测区域内
function isPointInRegions(x: number, y: number, z: number, regions: DetectionRegion[]): boolean {
  for (const region of regions) {
    if (!region.enabled) continue;
    for (const shape of region.shapes) {
      if (shape.type === 'box') {
        const halfX = shape.size.x / 2;
        const halfY = shape.size.y / 2;
        const halfZ = shape.size.z / 2;
        if (
          x >= shape.center.x - halfX && x <= shape.center.x + halfX &&
          y >= shape.center.y - halfY && y <= shape.center.y + halfY &&
          z >= shape.center.z - halfZ && z <= shape.center.z + halfZ
        ) {
          return true;
        }
      }
    }
  }
  return false;
}

// ============================================================================
// 模拟后端 Hook
// ============================================================================
// 核心设计思想：
// 1. useMockData 内部维护一个"模拟后端状态"（backendState）
// 2. 模拟后端的行为和真实后端完全一致：
//    - 校准期间：只发送点云数据，不发送入侵检测数据
//    - 校准完成后：开始发送完整数据（包括 clusterBboxes、projectionPositions 等）
// 3. 这样前端的所有逻辑（FIFO缓冲、显示等）都保持不变
// ============================================================================

export function useMockData(config: MockDataConfig) {
  const [isRunning, setIsRunning] = useState(false);
  const [latestMessage, setLatestMessage] = useState<PointCloudMessage | null>(null);
  const [statistics, setStatistics] = useState<Statistics>({
    fps: 0,
    pointCount: 0,
    totalFrames: 0,
    dataRate: 0,
  });

  // ========== 模拟后端状态 ==========
  // 这是核心：模拟后端自己管理校准和检测状态
  const [backendState, setBackendState] = useState<MockBackendState>({
    isCalibrating: false,
    calibrationProgress: { current: 0, total: 10 },
    isDetecting: false,
  });

  const frameIdRef = useRef(0);
  const startTimeRef = useRef(0);
  const intervalRef = useRef<number | null>(null);
  const calibrationIntervalRef = useRef<number | null>(null);
  const backgroundRef = useRef<{ positions: Float32Array; intensities: Float32Array } | null>(null);
  const configRef = useRef(config);
  configRef.current = config;

  // 使用 ref 存储 backendState，让 interval 回调能访问最新值
  const backendStateRef = useRef(backendState);
  backendStateRef.current = backendState;

  // ========== 开始校准（模拟后端行为）==========
  // 真实后端：收到配置后开始校准，校准期间只发送点云数据
  // 模拟后端：调用此方法后开始校准，校准期间只发送点云数据
  const startCalibration = useCallback(() => {
    if (!isRunning) {
      console.warn('[MockBackend] Cannot start calibration: simulation not running');
      return;
    }

    console.log('[MockBackend] Starting calibration...');

    // 开始校准
    setBackendState(prev => ({
      ...prev,
      isCalibrating: true,
      isDetecting: false,
      calibrationProgress: { current: 0, total: 10 }
    }));

    // 模拟校准进度（每秒更新一次）
    let progress = 0;
    calibrationIntervalRef.current = window.setInterval(() => {
      progress += 1;
      console.log(`[MockBackend] Calibration progress: ${progress}/10`);

      setBackendState(prev => ({
        ...prev,
        calibrationProgress: { current: progress, total: 10 }
      }));

      if (progress >= 10) {
        // 校准完成
        if (calibrationIntervalRef.current) {
          clearInterval(calibrationIntervalRef.current);
          calibrationIntervalRef.current = null;
        }

        console.log('[MockBackend] Calibration complete, starting detection');
        setBackendState(prev => ({
          ...prev,
          isCalibrating: false,
          isDetecting: true  // 校准完成后才开始检测
        }));
      }
    }, 1000);
  }, [isRunning]);

  // ========== 停止检测 ==========
  const stopDetection = useCallback(() => {
    console.log('[MockBackend] Stopping detection');

    // 清除校准定时器
    if (calibrationIntervalRef.current) {
      clearInterval(calibrationIntervalRef.current);
      calibrationIntervalRef.current = null;
    }

    setBackendState({
      isCalibrating: false,
      calibrationProgress: { current: 0, total: 10 },
      isDetecting: false,
    });
  }, []);

  // ========== 启动模拟 ==========
  const start = useCallback(() => {
    if (isRunning) return;

    console.log('[MockBackend] Starting simulation');
    setIsRunning(true);
    startTimeRef.current = Date.now();
    frameIdRef.current = 0;

    // 重置后端状态
    setBackendState({
      isCalibrating: false,
      calibrationProgress: { current: 0, total: 10 },
      isDetecting: false,
    });

    // 预生成背景点云
    backgroundRef.current = generateBackgroundPoints();

    const interval = 1000 / config.fps;

    intervalRef.current = window.setInterval(() => {
      const currentConfig = configRef.current;
      const currentBackendState = backendStateRef.current;
      const currentTime = (Date.now() - startTimeRef.current) / 1000;
      frameIdRef.current++;

      // 收集所有点
      const allPositions: number[] = [];
      const allIntensities: number[] = [];
      const intrusionFlags: number[] = [];

      // 添加背景点
      if (backgroundRef.current) {
        const bg = backgroundRef.current;
        for (let i = 0; i < bg.positions.length; i++) {
          allPositions.push(bg.positions[i]);
        }
        for (let i = 0; i < bg.intensities.length; i++) {
          allIntensities.push(bg.intensities[i]);
          intrusionFlags.push(0);
        }
      }

      // 根据场景添加动态点（人形点云）
      const personPointRanges: Array<{ startIdx: number; endIdx: number }> = [];

      if (currentConfig.scenario === 'walking') {
        const pos = getWalkingPosition(currentTime, 0);
        const walkPhase = currentTime * 4;
        const person = generatePersonPoints(pos.x, 0, pos.z, 1.7, walkPhase);

        const startIdx = allPositions.length;
        for (let i = 0; i < person.positions.length; i++) {
          allPositions.push(person.positions[i]);
        }
        const endIdx = allPositions.length;
        personPointRanges.push({ startIdx, endIdx });

        for (let i = 0; i < person.intensities.length; i++) {
          allIntensities.push(person.intensities[i]);
          intrusionFlags.push(0);
        }
      } else if (currentConfig.scenario === 'multiple') {
        const personCount = 2 + Math.floor(Math.sin(currentTime * 0.2) + 1);
        for (let p = 0; p < personCount; p++) {
          const pos = getWalkingPosition(currentTime + p * 10, p);
          const walkPhase = currentTime * 4 + p * Math.PI;
          const person = generatePersonPoints(pos.x, 0, pos.z, 1.7, walkPhase);

          const startIdx = allPositions.length;
          for (let i = 0; i < person.positions.length; i++) {
            allPositions.push(person.positions[i]);
          }
          const endIdx = allPositions.length;
          personPointRanges.push({ startIdx, endIdx });

          for (let i = 0; i < person.intensities.length; i++) {
            allIntensities.push(person.intensities[i]);
            intrusionFlags.push(0);
          }
        }
      } else if (currentConfig.scenario === 'loitering') {
        const pos = getLoiteringPosition(currentTime);
        const person = generatePersonPoints(pos.x, 0, pos.z, 1.7, pos.phase);

        const startIdx = allPositions.length;
        for (let i = 0; i < person.positions.length; i++) {
          allPositions.push(person.positions[i]);
        }
        const endIdx = allPositions.length;
        personPointRanges.push({ startIdx, endIdx });

        for (let i = 0; i < person.intensities.length; i++) {
          allIntensities.push(person.intensities[i]);
          intrusionFlags.push(0);
        }
      } else if (currentConfig.scenario === 'searching') {
        const pos = getSearchingPosition(currentTime);
        const person = generatePersonPoints(pos.x, 0, pos.z, 1.7, pos.phase);

        const startIdx = allPositions.length;
        for (let i = 0; i < person.positions.length; i++) {
          allPositions.push(person.positions[i]);
        }
        const endIdx = allPositions.length;
        personPointRanges.push({ startIdx, endIdx });

        for (let i = 0; i < person.intensities.length; i++) {
          allIntensities.push(person.intensities[i]);
          intrusionFlags.push(0);
        }
      } else if (currentConfig.scenario === 'waiting') {
        const pos = getWaitingPosition(currentTime);
        const person = generatePersonPoints(pos.x, 0, pos.z, 1.7, pos.phase);

        const startIdx = allPositions.length;
        for (let i = 0; i < person.positions.length; i++) {
          allPositions.push(person.positions[i]);
        }
        const endIdx = allPositions.length;
        personPointRanges.push({ startIdx, endIdx });

        for (let i = 0; i < person.intensities.length; i++) {
          allIntensities.push(person.intensities[i]);
          intrusionFlags.push(0);
        }
      } else if (currentConfig.scenario === 'suspicious') {
        const pos = getSuspiciousPosition(currentTime);
        if (pos.isVisible) {
          const person = generatePersonPoints(pos.x, 0, pos.z, 1.7, pos.phase);

          const startIdx = allPositions.length;
          for (let i = 0; i < person.positions.length; i++) {
            allPositions.push(person.positions[i]);
          }
          const endIdx = allPositions.length;
          personPointRanges.push({ startIdx, endIdx });

          for (let i = 0; i < person.intensities.length; i++) {
            allIntensities.push(person.intensities[i]);
            intrusionFlags.push(0);
          }
        }
      } else if (currentConfig.scenario === 'meeting') {
        // 会面场景：多人交互
        const persons = getMeetingPositions(currentTime);
        for (const personState of persons) {
          const person = generatePersonPoints(personState.x, 0, personState.z, 1.7, personState.phase);

          const startIdx = allPositions.length;
          for (let i = 0; i < person.positions.length; i++) {
            allPositions.push(person.positions[i]);
          }
          const endIdx = allPositions.length;
          personPointRanges.push({ startIdx, endIdx });

          for (let i = 0; i < person.intensities.length; i++) {
            allIntensities.push(person.intensities[i]);
            intrusionFlags.push(0);
          }
        }
      }

      // 添加噪声点
      const noiseCount = Math.floor(currentConfig.noiseLevel * 50);
      for (let i = 0; i < noiseCount; i++) {
        allPositions.push(
          (Math.random() - 0.5) * 6,
          Math.random() * 2.5,
          (Math.random() - 0.5) * 6
        );
        allIntensities.push(Math.random() * 0.3);
        intrusionFlags.push(0);
      }

      // ========== 入侵检测数据生成 ==========
      // 关键：只有当 backendState.isDetecting 为 true 时才生成
      // 这模拟了真实后端的行为：校准完成后才发送入侵检测数据
      const regions = currentConfig.regions || [];
      const clusterBboxes: number[] = [];
      const projectionPositions: number[] = [];
      let intrusionClusterCount = 0;
      let totalIntrusionPoints = 0;

      // 只有在检测模式下才生成入侵检测数据
      if (currentBackendState.isDetecting && regions.length > 0) {
        // 1. 只标记【人形点云中在检测区域内的点】为入侵点
        // 背景点永远不标记为入侵点（模拟真实后端的基线过滤）
        for (const range of personPointRanges) {
          for (let i = range.startIdx; i < range.endIdx; i += 3) {
            const idx = i / 3;
            const x = allPositions[i];
            const y = allPositions[i + 1];
            const z = allPositions[i + 2];
            if (isPointInRegions(x, y, z, regions)) {
              intrusionFlags[idx] = 1;
              totalIntrusionPoints++;
            }
          }
        }

        // 2. 计算聚类边界框（只包含在检测区域内的点）
        for (const range of personPointRanges) {
          // 使用新函数：只计算区域内点的边界框
          const bbox = calculateBboxFromPointsInRegion(allPositions, range.startIdx, range.endIdx, regions);

          // 只有当区域内有足够的点时才显示边界框
          if (bbox && bbox.pointCount >= 10) {
            intrusionClusterCount++;
            clusterBboxes.push(
              bbox.minX, bbox.minY, bbox.minZ,
              bbox.maxX, bbox.maxY, bbox.maxZ
            );
          }
        }

        // 3. 生成投影点数据
        const projMode = currentConfig.projectionMode;
        if (projMode && projMode !== 'none' && totalIntrusionPoints > 0) {
          for (let i = 0; i < intrusionFlags.length; i++) {
            if (intrusionFlags[i] === 1) {
              const x = allPositions[i * 3];
              const y = allPositions[i * 3 + 1];
              const z = allPositions[i * 3 + 2];

              let u = 0, v = 0;

              switch (projMode) {
                case 'plane_yoz':
                  u = (z + 3) / 6;
                  v = y / 2.5;
                  break;
                case 'plane_xoy':
                  u = (x + 3) / 6;
                  v = (z + 3) / 6;
                  break;
                case 'plane_xoz':
                  u = (x + 3) / 6;
                  v = y / 2.5;
                  break;
                case 'radial_full':
                case 'radial_horizontal':
                  u = (z + 3) / 6;
                  v = y / 2.5;
                  break;
                default:
                  continue;
              }

              if (u >= 0 && u <= 1 && v >= 0 && v <= 1) {
                projectionPositions.push(u, v, 0);
              }
            }
          }
        }
      }

      const pointCount = allIntensities.length;

      const message: PointCloudMessage = {
        type: 'pointcloud',
        timestamp: currentTime,
        frame_id: frameIdRef.current,
        point_count: pointCount,
        ring_num: 18,
        sample_rate: 1.0,
        points: [],
        positions: new Float32Array(allPositions),
        intensities: new Float32Array(allIntensities),
        intrusionFlags: new Uint8Array(intrusionFlags),
        projectionPositions: projectionPositions.length > 0 ? new Float32Array(projectionPositions) : undefined,
        clusterBboxes: clusterBboxes.length > 0 ? new Float32Array(clusterBboxes) : undefined,
        motionIntensity: intrusionClusterCount > 0 ? 0.3 + Math.random() * 0.4 : 0,
        clusterCount: intrusionClusterCount,
        avgMotionIntensity: intrusionClusterCount > 0 ? 0.4 + Math.random() * 0.3 : 0,
      };

      setLatestMessage(message);

      // 统计数据
      const fpsVariation = Math.floor(Math.random() * 5) - 2;
      const actualFps = Math.max(5, currentConfig.fps + fpsVariation);
      const dataRateBase = (pointCount * 16) / 1024;
      const dataRateVariation = dataRateBase * (0.9 + Math.random() * 0.2);

      setStatistics(prev => ({
        fps: actualFps,
        pointCount,
        totalFrames: prev.totalFrames + 1,
        dataRate: dataRateVariation,
      }));
    }, interval);
  }, [isRunning, config]);

  // ========== 停止模拟 ==========
  const stop = useCallback(() => {
    console.log('[MockBackend] Stopping simulation');

    if (intervalRef.current) {
      clearInterval(intervalRef.current);
      intervalRef.current = null;
    }
    if (calibrationIntervalRef.current) {
      clearInterval(calibrationIntervalRef.current);
      calibrationIntervalRef.current = null;
    }

    setIsRunning(false);
    setBackendState({
      isCalibrating: false,
      calibrationProgress: { current: 0, total: 10 },
      isDetecting: false,
    });
  }, []);

  // 清理
  useEffect(() => {
    return () => {
      if (intervalRef.current) {
        clearInterval(intervalRef.current);
      }
      if (calibrationIntervalRef.current) {
        clearInterval(calibrationIntervalRef.current);
      }
    };
  }, []);

  return {
    isRunning,
    latestMessage,
    statistics,
    start,
    stop,
    // 新增：模拟后端状态和控制方法
    backendState,
    startCalibration,
    stopDetection,
  };
}
