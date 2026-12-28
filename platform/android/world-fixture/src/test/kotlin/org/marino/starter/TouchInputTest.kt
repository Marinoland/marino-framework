package org.marino.starter

import org.json.JSONObject
import org.mozilla.javascript.Context
import org.mozilla.javascript.ScriptableObject
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertTrue

class TouchInputTest {
    class InputHost(val input: InputSnapshot)

    @Test
    fun rhinoCanReadInputAndInvokeItsActions() {
        val input = InputSnapshot()
        input.load(JSONObject("""{"maps":[{"name":"game","actions":[
            {"name":"fire","kind":"button","bindings":[{"code":"Space"}]}
        ]}]}"""))
        val context = Context.enter()
        try {
            context.wrapFactory.isJavaPrimitiveWrap = false
            val scope = context.initStandardObjects()
            ScriptableObject.putProperty(scope, "api", Context.javaToJS(InputHost(input), scope))
            assertEquals(0.0, Context.toNumber(context.evaluateString(
                scope, "api.input.action('fire').value", "test", 1, null,
            )))
        } finally {
            Context.exit()
        }
    }

    @Test
    fun controlsDriveInputAndPreserveKeyboardFallbackAndEdges() {
        val scene = parseGraphicsDocument(
            """{"objects":[
                {"id":"stick","x":60,"y":100,"components":[{"type":"stick","action":"move","radius":40}]},
                {"id":"button","x":200,"y":100,"components":[{"type":"touchButton","action":"fire","radius":30}]}
            ]}""", "Scene", "test.scene",
        )
        val world = GraphicsWorld("test")
        val loaded = loadScene(scene, "test.scene") { error("Unexpected resource $it") }
        loaded.placements.forEach { world.place(it) }
        val input = InputSnapshot { name ->
            world.actionReading(name)?.let { ControlActionReading(it.button, it.active, it.x, it.y, it.value) }
        }
        input.load(JSONObject("""{"maps":[{"name":"game","actions":[
            {"name":"move","kind":"axis2","bindings":[{"positiveX":"D"}]},
            {"name":"fire","kind":"button","bindings":[{"code":"Space"}]}
        ]}]}"""))

        fun value(name: String, property: String): Double {
            val result = input.action(name)
            return (result.get(property, result) as Number).toDouble()
        }
        fun frame() { input.prepareFrame(); input.beginFrame() }

        input.noteKey("Space", true, true)
        input.noteKey("D", true, true)
        frame()
        assertEquals(1.0, value("fire", "value"))
        assertEquals(1.0, value("move", "x"))
        assertTrue(input.pressed("fire"))

        assertFalse(world.offerPointer("down", 400.0, 100.0, 3))
        assertTrue(world.offerPointer("down", 60.0, 100.0, 1))
        assertTrue(world.offerPointer("move", 20.0, 100.0, 1))
        assertTrue(world.offerPointer("down", 200.0, 100.0, 2))
        val visuals = world.visuals()
        assertEquals(4, visuals.size)
        assertEquals(20.0, visuals.first { it.id == "stick#control0-knob" }.x)
        assertTrue(visuals.all { it.circle && it.space == "screen" })
        input.noteKey("Space", false, true)
        frame()
        assertEquals(-1.0, value("move", "x"))
        assertEquals(1.0, value("fire", "value"))
        assertFalse(input.released("fire"))

        assertTrue(world.offerPointer("cancel", 20.0, 100.0, 1))
        assertTrue(world.offerPointer("cancel", 200.0, 100.0, 2))
        assertFalse(world.offerPointer("move", 20.0, 100.0, 1))
        frame()
        assertEquals(1.0, value("move", "x"))
        assertEquals(0.0, value("fire", "value"))
        assertTrue(input.released("fire"))

        assertTrue(world.offerPointer("down", 200.0, 100.0, 3))
        input.noteControlPress(world.pointerButtonAction(3)!!)
        assertTrue(world.offerPointer("up", 200.0, 100.0, 3))
        frame()
        assertTrue(input.pressed("fire"))
        assertTrue(input.released("fire"))
        assertEquals(0.0, value("fire", "value"))
    }
}
