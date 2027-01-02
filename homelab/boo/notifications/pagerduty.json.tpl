{
  "type": "notification",
  "name": "PagerDuty",
  "active": true,
  "config": {
    "type": "PagerDuty",
    "name": "PagerDuty",
    "pagerdutyIntegrationUrl": "https://events.pagerduty.com/v2/enqueue",
    "pagerdutyIntegrationKey": "{{ op://adcbsm44sq5jkjf5hh7jmhdtg4/boo-pagerduty/credential }}",
    "pagerdutyPriority": "critical",
    "pagerdutyAutoResolve": "resolve"
  }
}
