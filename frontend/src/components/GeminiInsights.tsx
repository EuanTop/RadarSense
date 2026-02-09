/**
 * RadarSense - Gemini Insights 面板组件
 *
 * 显示 AI 行为分析结果
 * 位置：左侧栏
 */

import { useTranslation } from 'react-i18next'
import type { GeminiInsight, EventSequence, BehaviorPattern, EngagementState, SocialRelation } from '../types/eventTokens'
import './GeminiInsights.css'

interface GeminiInsightsProps {
  insight: GeminiInsight | null
  insightHistory: GeminiInsight[]
  eventSequence: EventSequence | null
  isAnalyzing: boolean
  enabled: boolean
  onToggle: (enabled: boolean) => void
  onOpenSettings: () => void
  isConnected: boolean
  error: string | null
}

// 参与状态颜色
const stateColors: Record<EngagementState, string> = {
  engaged: '#4CAF50',
  hesitant: '#FF9800',
  disengaged: '#9E9E9E',
  exploring: '#2196F3'
}

// 社交关系颜色
const relationColors: Record<SocialRelation, string> = {
  strangers: '#9E9E9E',
  acquaintances: '#FF9800',
  companions: '#4CAF50',
  unknown: '#666'
}

// 行为模式图标
const patternIcons: Record<BehaviorPattern, string> = {
  confident_entry: '🚶',
  hesitant_approach: '🤔',
  exploring: '🔍',
  loitering: '⏱️',
  quick_pass: '💨',
  repeated_entry: '🔄',
  surveillance: '👀',
  waiting: '⏸️',
  meeting: '🤝',
  following: '👥',
  coordinated: '🎯',
  handoff: '🔀',
  unknown: '❓'
}

export function GeminiInsights({
  insight,
  insightHistory,
  eventSequence,
  isAnalyzing,
  enabled,
  onToggle,
  onOpenSettings,
  isConnected,
  error
}: GeminiInsightsProps) {
  const { t } = useTranslation()

  return (
    <div className="gemini-insights">
      {/* 标题栏 */}
      <div className="insights-header">
        <h3>🤖 {t('gemini.title')}</h3>
        <div className="header-controls">
          <button
            className="settings-btn"
            onClick={onOpenSettings}
            title={t('gemini.settings.title')}
          >
            ⚙️
          </button>
          <label className="toggle-switch">
            <input
              type="checkbox"
              checked={enabled}
              onChange={(e) => onToggle(e.target.checked)}
            />
            <span className="slider"></span>
          </label>
        </div>
      </div>

      {/* 连接状态 */}
      <div className={`connection-status ${isConnected ? 'connected' : 'disconnected'}`}>
        {isConnected ? (
          <span>✓ {t('gemini.connected')}</span>
        ) : (
          <span>○ {t('gemini.disconnected')}</span>
        )}
      </div>

      {/* 错误信息 */}
      {error && (
        <div className="error-message">
          ⚠️ {error}
        </div>
      )}

      {/* 主内容区 */}
      {enabled && (
        <>
          {/* 当前洞察 */}
          {insight ? (
            <div className="current-insight">
              <div className="insight-main">
                <span className="pattern-icon">
                  {patternIcons[insight.behaviorPattern]}
                </span>
                <div className="insight-content">
                  <div className="behavior-pattern">
                    {t(`gemini.patterns.${insight.behaviorPattern}`)}
                  </div>
                  <div
                    className="engagement-state"
                    style={{ color: stateColors[insight.engagementState] }}
                  >
                    {t(`gemini.states.${insight.engagementState}`)}
                  </div>
                </div>
                <div className="confidence-badge">
                  {Math.round(insight.confidence * 100)}%
                </div>
              </div>

              {/* 叙事性总结 - 最重要的深度推理结果 */}
              {insight.narrativeSummary && (
                <div className="narrative-summary">
                  📖 {insight.narrativeSummary}
                </div>
              )}

              <div className="insight-reasoning">
                {insight.reasoning}
              </div>

              {/* 深度推理信息 */}
              <div className="deep-insights">
                {/* 社交关系 */}
                {insight.socialRelation && insight.socialRelation !== 'unknown' && (
                  <div className="insight-tag">
                    <span className="tag-label">{t('gemini.socialRelation')}</span>
                    <span
                      className="tag-value"
                      style={{ color: relationColors[insight.socialRelation] }}
                    >
                      {t(`gemini.relations.${insight.socialRelation}`)}
                    </span>
                  </div>
                )}

                {/* 意图推断 */}
                {insight.intentInference && (
                  <div className="intent-inference">
                    🎯 {insight.intentInference}
                  </div>
                )}

                {/* 异常得分 */}
                {insight.anomalyScore !== undefined && insight.anomalyScore > 0.3 && (
                  <div className={`anomaly-score ${insight.anomalyScore > 0.7 ? 'high' : 'medium'}`}>
                    ⚠️ {t('gemini.anomalyScore')}: {Math.round(insight.anomalyScore * 100)}%
                  </div>
                )}
              </div>

              {insight.suggestedAction && (
                <div className="suggested-action">
                  💡 {insight.suggestedAction}
                </div>
              )}
            </div>
          ) : (
            <div className="no-insight">
              {isAnalyzing ? (
                <span className="analyzing">⏳ {t('gemini.analyzing')}</span>
              ) : (
                <span>{t('gemini.waitingForEvents')}</span>
              )}
            </div>
          )}

          {/* 事件时间线 */}
          {eventSequence && eventSequence.tokens.length > 0 && (
            <div className="event-timeline">
              <div className="timeline-header">
                {t('gemini.recentEvents')} ({eventSequence.tokens.length})
              </div>
              <div className="timeline-tokens">
                {eventSequence.tokens.slice(-8).map((token, idx) => (
                  <span
                    key={idx}
                    className={`token token-${token.type.toLowerCase().replace('_', '-')}`}
                    title={`${token.type} @ ${token.relativeTime.toFixed(1)}s`}
                  >
                    {token.type.replace('_ZONE', '').replace('_', ' ')}
                  </span>
                ))}
              </div>
            </div>
          )}

          {/* 洞察历史 */}
          {insightHistory.length > 1 && (
            <div className="insight-history">
              <div className="history-header">
                {t('gemini.history')}
              </div>
              <div className="history-list">
                {insightHistory.slice(1, 5).map((hist, idx) => (
                  <div key={idx} className="history-item">
                    <span className="history-pattern">
                      {patternIcons[hist.behaviorPattern]}
                    </span>
                    <span
                      className="history-state"
                      style={{ color: stateColors[hist.engagementState] }}
                    >
                      {t(`gemini.states.${hist.engagementState}`)}
                    </span>
                    <span className="history-time">
                      {new Date(hist.timestamp * 1000).toLocaleTimeString()}
                    </span>
                  </div>
                ))}
              </div>
            </div>
          )}
        </>
      )}
    </div>
  )
}
