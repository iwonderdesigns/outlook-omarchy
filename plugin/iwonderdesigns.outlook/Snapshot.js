function entries(rows, folder, limit) {
  if (!Array.isArray(rows) || rows.length > limit) throw Error("Invalid list")
  return rows.map(function(row) {
    if (!row || typeof row.label !== "string" || row.label.length > 160 ||
        typeof row.action !== "string" ||
        (row.action !== folder && !/^[a-f0-9]{32}$/.test(row.action)) ||
        !Number.isSafeInteger(row.time) || row.time < 0 || row.time > 8640000000000000)
      throw Error("Invalid entry")
    const parts = row.label.split(" — ")
    const split = folder === "inbox" && parts.length > 1
    return {title: split ? parts[0] : row.label, detail: split ? parts.slice(1).join(" — ") : "",
            action: row.action, time: row.time}
  })
}

function parse(line) {
  if (typeof line !== "string" || line.length > 65536) return null
  try {
    const data = JSON.parse(line)
    return {mail: entries(data.mail, "inbox", 5), events: entries(data.events, "calendar", 24),
            inboxRead: data.inboxRead === true, calendarRead: data.calendarRead === true,
            inboxChanged: data.inboxChanged === true, calendarChanged: data.calendarChanged === true,
            graph: ["connected", "pending", "available"].includes(data.graph) ? data.graph : "off"}
  } catch (_) {
    return null
  }
}
