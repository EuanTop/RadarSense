import { useTranslation } from 'react-i18next'
import { IntrusionEvent } from '../types/lidar'
import './IntrusionAlerts.css'

interface IntrusionAlertsProps {
  events: IntrusionEvent[]
  maxEvents?: number
}

export function IntrusionAlerts({ events, maxEvents = 10 }: IntrusionAlertsProps) {
  const { t, i18n } = useTranslation()

  // Format duration
  function formatDuration(seconds: number): string {
    if (seconds < 60) {
      return t('time.seconds', { count: Math.round(seconds * 10) / 10 })
    }
    const mins = Math.floor(seconds / 60)
    const secs = Math.floor(seconds % 60)
    return t('time.minutes', { mins, secs })
  }

  // Format time
  function formatTime(timestamp: number): string {
    const locale = i18n.language === 'zh' ? 'zh-CN' : 'en-US'
    return new Date(timestamp * 1000).toLocaleTimeString(locale, {
      hour: '2-digit',
      minute: '2-digit',
      second: '2-digit'
    })
  }

  // Sort by time descending, newest first
  const recentEvents = events.slice(-maxEvents).reverse()

  // Count ongoing events
  const ongoingCount = events.filter(e => e.is_ongoing).length

  if (events.length === 0) {
    return (
      <div className="intrusion-alerts">
        <div className="alerts-header">
          <h3>{t('intrusion.title')}</h3>
          <span className="status-badge safe">{t('intrusion.safe')}</span>
        </div>
        <div className="no-alerts">
          <div className="no-alerts-icon">✓</div>
          <div>{t('intrusion.noEvents')}</div>
        </div>
      </div>
    )
  }

  return (
    <div className="intrusion-alerts">
      <div className="alerts-header">
        <h3>{t('intrusion.title')}</h3>
        <div className="alerts-stats">
          {ongoingCount > 0 && (
            <span className="status-badge danger pulse">
              {t('intrusion.ongoing', { count: ongoingCount })}
            </span>
          )}
          <span className="event-count">{t('intrusion.events', { count: events.length })}</span>
        </div>
      </div>

      <div className="alerts-list">
        {recentEvents.map((event, index) => (
          <div
            key={`${event.region_id}_${event.timestamp}_${index}`}
            className={`alert-item ${event.is_ongoing ? 'ongoing' : 'ended'}`}
          >
            <div className="alert-status">
              {event.is_ongoing ? (
                <span className="status-indicator active" title={t('intrusion.inProgress')}>●</span>
              ) : (
                <span className="status-indicator inactive" title={t('intrusion.ended')}>○</span>
              )}
            </div>

            <div className="alert-content">
              <div className="alert-main">
                <span className="alert-time">{formatTime(event.start_time)}</span>
                <span className="alert-region">{event.region_name}</span>
                <span className={`alert-duration ${event.is_ongoing ? 'ongoing' : ''}`}>
                  {formatDuration(event.duration)}
                </span>
              </div>

              <div className="alert-meta">
                <span className="meta-item">
                  <span className="meta-label">{t('intrusion.pointCount')}</span>
                  <span className="meta-value">{event.total_point_count}</span>
                </span>
                {event.clusters && event.clusters.length > 0 && (
                  <span className="meta-item">
                    <span className="meta-label">{t('intrusion.clusters')}</span>
                    <span className="meta-value">{event.clusters.length}</span>
                  </span>
                )}
              </div>
            </div>
          </div>
        ))}
      </div>
    </div>
  )
}
