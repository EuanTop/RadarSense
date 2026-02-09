/**
 * RadarSense - AI 设置弹窗组件
 *
 * 支持多种 AI 提供商配置：
 * - Gemini (官方)
 * - Custom API (OpenAI 兼容)
 */

import { useState, useEffect } from 'react'
import { useTranslation } from 'react-i18next'
import { createDefaultProvider } from '../services/aiService'
import type { AIProvider, AIProviderType } from '../types/eventTokens'
import './GeminiSettings.css'

interface GeminiSettingsProps {
  onClose: () => void
  provider: AIProvider | null
  onProviderChange: (provider: AIProvider) => Promise<{ success: boolean; message: string }>
  onTestConnection: () => Promise<{ success: boolean; message: string }>
  onFetchModels: () => Promise<{ success: boolean; models: string[]; message?: string }>
  isConnected: boolean
}

export function GeminiSettings({
  onClose,
  provider,
  onProviderChange,
  onTestConnection,
  onFetchModels,
  isConnected: _isConnected
}: GeminiSettingsProps) {
  const { t } = useTranslation()

  // 表单状态
  const [providerType, setProviderType] = useState<AIProviderType>('gemini')
  const [apiKey, setApiKey] = useState('')
  const [baseURL, setBaseURL] = useState('https://www.packyapi.com')
  const [selectedModel, setSelectedModel] = useState('')
  const [maxTokens, setMaxTokens] = useState(1024)
  const [temperature, setTemperature] = useState(0.7)

  // 模型列表状态
  const [availableModels, setAvailableModels] = useState<string[]>([])
  const [isLoadingModels, setIsLoadingModels] = useState(false)

  // UI 状态
  const [isTesting, setIsTesting] = useState(false)
  const [isSaving, setIsSaving] = useState(false)
  const [testResult, setTestResult] = useState<{ success: boolean; message: string } | null>(null)

  // 初始化表单
  useEffect(() => {
    if (provider) {
      setProviderType(provider.type)
      setApiKey(provider.apiKey)
      setBaseURL(provider.baseURL || 'https://www.packyapi.com')
      setSelectedModel(provider.selectedModel)
      setMaxTokens(provider.maxTokens)
      setTemperature(provider.temperature)
    } else {
      const defaultProvider = createDefaultProvider('gemini')
      setProviderType(defaultProvider.type)
      setSelectedModel(defaultProvider.selectedModel)
      setMaxTokens(defaultProvider.maxTokens)
      setTemperature(defaultProvider.temperature)
    }
  }, [provider])

  // 当 API Key 变化时，尝试获取模型列表
  useEffect(() => {
    if (apiKey && apiKey.length > 10) {
      loadModels()
    } else {
      setAvailableModels([])
    }
  }, [apiKey, providerType, baseURL])

  // 获取模型列表
  const loadModels = async () => {
    setIsLoadingModels(true)
    setAvailableModels([])

    // 先保存当前配置以便获取模型
    const tempProvider: AIProvider = {
      type: providerType,
      name: providerType === 'gemini' ? 'Gemini' : 'Custom API',
      apiKey,
      baseURL: providerType === 'custom' ? baseURL : undefined,
      selectedModel,
      maxTokens,
      temperature
    }

    await onProviderChange(tempProvider)
    const result = await onFetchModels()

    if (result.success && result.models.length > 0) {
      setAvailableModels(result.models)
      // 如果当前选择的模型不在列表中，选择第一个
      if (!result.models.includes(selectedModel)) {
        setSelectedModel(result.models[0])
      }
    }

    setIsLoadingModels(false)
  }

  // 切换提供商类型时更新默认值
  const handleProviderTypeChange = (type: AIProviderType) => {
    setProviderType(type)
    setAvailableModels([])
    const defaultProvider = createDefaultProvider(type)
    setSelectedModel(defaultProvider.selectedModel)
    if (type === 'custom') {
      setBaseURL(defaultProvider.baseURL || 'https://www.packyapi.com')
    }
  }

  // 保存配置
  const handleSave = async () => {
    setIsSaving(true)
    setTestResult(null)

    const newProvider: AIProvider = {
      type: providerType,
      name: providerType === 'gemini' ? 'Gemini' : 'Custom API',
      apiKey,
      baseURL: providerType === 'custom' ? baseURL : undefined,
      selectedModel,
      maxTokens,
      temperature
    }

    const result = await onProviderChange(newProvider)
    setIsSaving(false)

    if (result.success) {
      onClose()
    } else {
      setTestResult(result)
    }
  }

  // 测试连接
  const handleTest = async () => {
    setIsTesting(true)
    setTestResult(null)

    // 先保存配置
    const newProvider: AIProvider = {
      type: providerType,
      name: providerType === 'gemini' ? 'Gemini' : 'Custom API',
      apiKey,
      baseURL: providerType === 'custom' ? baseURL : undefined,
      selectedModel,
      maxTokens,
      temperature
    }

    await onProviderChange(newProvider)
    const result = await onTestConnection()
    setTestResult(result)
    setIsTesting(false)
  }

  return (
    <div className="settings-overlay" onClick={onClose}>
      <div className="settings-modal" onClick={e => e.stopPropagation()}>
        <div className="settings-header">
          <h2>⚙️ {t('gemini.settings.title')}</h2>
          <button className="close-btn" onClick={onClose}>×</button>
        </div>

        <div className="settings-content">
          {/* 提供商选择 */}
          <div className="form-group">
            <label>{t('gemini.settings.provider')}</label>
            <div className="provider-tabs">
              <button
                className={`provider-tab ${providerType === 'gemini' ? 'active' : ''}`}
                onClick={() => handleProviderTypeChange('gemini')}
              >
                Gemini
              </button>
              <button
                className={`provider-tab ${providerType === 'custom' ? 'active' : ''}`}
                onClick={() => handleProviderTypeChange('custom')}
              >
                Custom API
              </button>
            </div>
          </div>

          {/* API Key */}
          <div className="form-group">
            <label>{t('gemini.settings.apiKey')}</label>
            <input
              type="password"
              value={apiKey}
              onChange={e => setApiKey(e.target.value)}
              placeholder={providerType === 'gemini' ? 'AIza...' : 'sk-...'}
            />
          </div>

          {/* Custom API 特有配置 */}
          {providerType === 'custom' && (
            <div className="form-group">
              <label>{t('gemini.settings.baseURL')}</label>
              <input
                type="text"
                value={baseURL}
                onChange={e => setBaseURL(e.target.value)}
                placeholder="https://www.packyapi.com"
              />
              <span className="hint">{t('gemini.settings.baseURLHint')}</span>
            </div>
          )}

          {/* 模型选择 */}
          <div className="form-group">
            <label>{t('gemini.settings.model')}</label>
            <div className="model-select-wrapper">
              <select
                value={selectedModel}
                onChange={e => setSelectedModel(e.target.value)}
                disabled={isLoadingModels}
              >
                {availableModels.length > 0 ? (
                  availableModels.map(model => (
                    <option key={model} value={model}>{model}</option>
                  ))
                ) : (
                  // 默认选项
                  providerType === 'gemini' ? (
                    <>
                      <option value="gemini-2.0-flash">gemini-2.0-flash</option>
                      <option value="gemini-2.0-flash-lite">gemini-2.0-flash-lite</option>
                      <option value="gemini-1.5-flash">gemini-1.5-flash</option>
                      <option value="gemini-1.5-pro">gemini-1.5-pro</option>
                    </>
                  ) : (
                    <>
                      <option value="gpt-4o">gpt-4o</option>
                      <option value="gpt-4o-mini">gpt-4o-mini</option>
                      <option value="gpt-4-turbo">gpt-4-turbo</option>
                      <option value="gpt-3.5-turbo">gpt-3.5-turbo</option>
                    </>
                  )
                )}
              </select>
              {isLoadingModels && (
                <span className="model-loading">...</span>
              )}
              {!isLoadingModels && apiKey && (
                <button
                  className="refresh-models-btn"
                  onClick={loadModels}
                  disabled={isLoadingModels}
                  title="Refresh models"
                >
                  ↻
                </button>
              )}
            </div>
            {availableModels.length > 0 && (
              <span className="hint">{availableModels.length} models available</span>
            )}
          </div>

          {/* 高级设置 */}
          <details className="advanced-settings">
            <summary>{t('gemini.settings.advanced')}</summary>
            <div className="advanced-content">
              <div className="form-group">
                <label>{t('gemini.settings.maxTokens')}</label>
                <input
                  type="number"
                  value={maxTokens}
                  onChange={e => setMaxTokens(parseInt(e.target.value) || 1024)}
                  min={100}
                  max={4096}
                />
              </div>
              <div className="form-group">
                <label>{t('gemini.settings.temperature')}</label>
                <input
                  type="range"
                  value={temperature}
                  onChange={e => setTemperature(parseFloat(e.target.value))}
                  min={0}
                  max={1}
                  step={0.1}
                />
                <span className="value">{temperature}</span>
              </div>
            </div>
          </details>

          {/* 测试结果 */}
          {testResult && (
            <div className={`test-result ${testResult.success ? 'success' : 'error'}`}>
              {testResult.success ? '✓' : '✗'} {testResult.message}
            </div>
          )}
        </div>

        <div className="settings-footer">
          <button
            className="test-btn"
            onClick={handleTest}
            disabled={!apiKey || isTesting}
          >
            {isTesting ? '...' : '⚡'} {t('gemini.settings.test')}
          </button>
          <button
            className="save-btn"
            onClick={handleSave}
            disabled={!apiKey || isSaving}
          >
            {isSaving ? '...' : '✓'} {t('gemini.settings.save')}
          </button>
        </div>
      </div>
    </div>
  )
}
