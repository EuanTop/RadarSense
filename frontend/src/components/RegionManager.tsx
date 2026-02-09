import { useState } from 'react'
import { DetectionRegion, Box } from '../types/detection'
import './RegionManager.css'

interface RegionManagerProps {
  regions: DetectionRegion[]
  onRegionsChange: (regions: DetectionRegion[]) => void
  onSendConfig: () => void
}

export function RegionManager({ regions, onRegionsChange, onSendConfig }: RegionManagerProps) {
  const [editingId, setEditingId] = useState<string | null>(null)

  const addRegion = () => {
    const newRegion: DetectionRegion = {
      id: `region_${Date.now()}`,
      name: `区域 ${regions.length + 1}`,
      enabled: true,
      shapes: []
    }
    onRegionsChange([...regions, newRegion])
  }

  const deleteRegion = (id: string) => {
    onRegionsChange(regions.filter(r => r.id !== id))
  }

  const toggleRegion = (id: string) => {
    onRegionsChange(regions.map(r => 
      r.id === id ? { ...r, enabled: !r.enabled } : r
    ))
  }

  const updateRegionName = (id: string, name: string) => {
    onRegionsChange(regions.map(r => 
      r.id === id ? { ...r, name } : r
    ))
  }

  const addBoxToRegion = (regionId: string) => {
    onRegionsChange(regions.map(r => {
      if (r.id === regionId) {
        const newBox: Box = {
          type: 'box',
          center: { x: 0, y: 0, z: 0.5 },
          size: { x: 1, y: 1, z: 1 }
        }
        return { ...r, shapes: [...r.shapes, newBox] }
      }
      return r
    }))
  }

  const deleteShape = (regionId: string, shapeIndex: number) => {
    onRegionsChange(regions.map(r => {
      if (r.id === regionId) {
        return { ...r, shapes: r.shapes.filter((_, i) => i !== shapeIndex) }
      }
      return r
    }))
  }

  const updateBox = (regionId: string, shapeIndex: number, box: Box) => {
    onRegionsChange(regions.map(r => {
      if (r.id === regionId) {
        return {
          ...r,
          shapes: r.shapes.map((s, i) => i === shapeIndex ? box : s)
        }
      }
      return r
    }))
  }

  return (
    <div className="region-manager">
      <div className="manager-header">
        <h3>检测区域管理</h3>
        <div className="header-actions">
          <button onClick={addRegion} className="btn-add">
            ➕ 新建区域
          </button>
          <button onClick={onSendConfig} className="btn-send">
            📤 发送配置
          </button>
        </div>
      </div>

      <div className="regions-list">
        {regions.length === 0 ? (
          <div className="empty-state">
            暂无检测区域，点击"新建区域"开始
          </div>
        ) : (
          regions.map((region) => (
            <div key={region.id} className={`region-item ${!region.enabled ? 'disabled' : ''}`}>
              <div className="region-header">
                <input
                  type="checkbox"
                  checked={region.enabled}
                  onChange={() => toggleRegion(region.id)}
                />
                <input
                  type="text"
                  value={region.name}
                  onChange={(e) => updateRegionName(region.id, e.target.value)}
                  className="region-name-input"
                />
                <span className="shape-count">
                  {region.shapes.length} 个形状
                </span>
                <button onClick={() => setEditingId(editingId === region.id ? null : region.id)}>
                  {editingId === region.id ? '收起' : '编辑'}
                </button>
                <button onClick={() => deleteRegion(region.id)} className="btn-delete">
                  删除
                </button>
              </div>

              {editingId === region.id && (
                <div className="region-editor">
                  <div className="shapes-list">
                    {region.shapes.map((shape, index) => (
                      <div key={index} className="shape-item">
                        <span className="shape-type">立方体 {index + 1}</span>
                        {shape.type === 'box' && (
                          <div className="box-params">
                            <div className="param-group">
                              <label>中心 (x, y, z):</label>
                              <input
                                type="number"
                                step="0.1"
                                value={shape.center.x}
                                onChange={(e) => updateBox(region.id, index, {
                                  ...shape,
                                  center: { ...shape.center, x: parseFloat(e.target.value) || 0 }
                                })}
                              />
                              <input
                                type="number"
                                step="0.1"
                                value={shape.center.y}
                                onChange={(e) => updateBox(region.id, index, {
                                  ...shape,
                                  center: { ...shape.center, y: parseFloat(e.target.value) || 0 }
                                })}
                              />
                              <input
                                type="number"
                                step="0.1"
                                value={shape.center.z}
                                onChange={(e) => updateBox(region.id, index, {
                                  ...shape,
                                  center: { ...shape.center, z: parseFloat(e.target.value) || 0 }
                                })}
                              />
                            </div>
                            <div className="param-group">
                              <label>尺寸 (w, h, d):</label>
                              <input
                                type="number"
                                step="0.1"
                                min="0.1"
                                value={shape.size.x}
                                onChange={(e) => updateBox(region.id, index, {
                                  ...shape,
                                  size: { ...shape.size, x: Math.max(0.1, parseFloat(e.target.value) || 0.1) }
                                })}
                              />
                              <input
                                type="number"
                                step="0.1"
                                min="0.1"
                                value={shape.size.y}
                                onChange={(e) => updateBox(region.id, index, {
                                  ...shape,
                                  size: { ...shape.size, y: Math.max(0.1, parseFloat(e.target.value) || 0.1) }
                                })}
                              />
                              <input
                                type="number"
                                step="0.1"
                                min="0.1"
                                value={shape.size.z}
                                onChange={(e) => updateBox(region.id, index, {
                                  ...shape,
                                  size: { ...shape.size, z: Math.max(0.1, parseFloat(e.target.value) || 0.1) }
                                })}
                              />
                            </div>
                          </div>
                        )}
                        <button onClick={() => deleteShape(region.id, index)} className="btn-delete-shape">
                          删除形状
                        </button>
                      </div>
                    ))}
                  </div>
                  <button onClick={() => addBoxToRegion(region.id)} className="btn-add-shape">
                    ➕ 添加立方体
                  </button>
                </div>
              )}
            </div>
          ))
        )}
      </div>
    </div>
  )
}
