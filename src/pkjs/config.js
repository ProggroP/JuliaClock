// Clay configuration page.
// Each messageKey must match package.json exactly.
module.exports = [
  {
    "type": "heading",
    "defaultValue": "Julia Clock"
  },
  {
    "type": "section",
    "items": [
      {
        "type": "select",
        "messageKey": "SCHEME",
        "defaultValue": "0",
        "label": "Colour scheme",
        "options": [
          { "label": "Ocean", "value": "0" },
          { "label": "Fire", "value": "1" },
          { "label": "Violet", "value": "2" }
        ]
      }
    ]
  },
  {
    "type": "submit",
    "defaultValue": "Save"
  }
];
