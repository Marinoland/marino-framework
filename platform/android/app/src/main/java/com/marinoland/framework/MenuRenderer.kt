package com.marinoland.framework

import android.app.Activity
import android.view.Menu
import android.view.MenuItem
import android.view.View
import android.widget.Button
import android.widget.LinearLayout
import android.widget.PopupMenu
import android.widget.TextView
import org.json.JSONArray
import org.json.JSONObject

internal class MenuRenderer(
    private val activity: Activity,
    private val status: TextView?,
    private val uiConfiguration: UiConfiguration,
    private val dom: UiDom,
    private val actions: JavaScriptActionRuntime
) {
    private val groupIds = mutableMapOf<String, Int>()
    private var nextGroupId = 1

    fun addTo(menuBar: LinearLayout, menus: JSONArray, chrome: ThemeColors? = null) {
        for (menuIndex in 0 until menus.length()) {
            addMenu(menuBar, menus.getJSONObject(menuIndex), chrome)
        }
    }

    private fun addMenu(menuBar: LinearLayout, menu: JSONObject, chrome: ThemeColors?) {
        val popupButton = Button(activity).apply {
            text = uiConfiguration.requiredString(menu, "label")
            chrome?.foreground?.let { setTextColor(it) }
            chrome?.background?.let { setBackgroundColor(it) }
        }
        val popup = PopupMenu(activity, popupButton)
        addItems(popup.menu, menu.getJSONArray("items"), true)
        popupButton.setOnClickListener { popup.show() }
        menuBar.addView(popupButton, LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.WRAP_CONTENT,
            LinearLayout.LayoutParams.WRAP_CONTENT
        ))
    }

    fun showPopup(anchor: View, items: JSONArray) {
        val popup = PopupMenu(activity, anchor)
        addItems(popup.menu, items, false)
        popup.show()
    }

    private fun addItems(menu: Menu, items: JSONArray, commands: Boolean) {
        val groups = mutableSetOf<Int>()
        for (index in 0 until items.length()) {
            val item = items.getJSONObject(index)
            val text = uiConfiguration.requiredString(item, "text")
            if (item.has("items")) {
                addItems(menu.addSubMenu(text), item.getJSONArray("items"), commands)
                continue
            }
            val message = uiConfiguration.requiredString(item, "message")
            val action = item.optJSONObject("action")
            val group = if (item.has("group")) uiConfiguration.requiredString(item, "group") else ""
            val menuItem: MenuItem = if (group.isEmpty()) {
                menu.add(text)
            } else {
                val groupId = groupIds.getOrPut(group) { nextGroupId++ }
                groups.add(groupId)
                menu.add(groupId, Menu.NONE, Menu.NONE, text).apply { isCheckable = true }
            }
            if (group.isNotEmpty()) dom.registerMenuItem(group, menuItem)
            else if (commands) dom.registerMenuCommand(text, menuItem)
            menuItem.setOnMenuItemClickListener {
                status?.text = message
                if (group.isNotEmpty()) dom.setMenuChoice(group, text)
                if (action != null) {
                    actions.invokeAction(action.getString("function"))
                }
                true
            }
        }
        for (groupId in groups) menu.setGroupCheckable(groupId, true, true)
    }
}
