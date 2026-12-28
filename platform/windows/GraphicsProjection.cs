namespace Marino.Windows;

static class GraphicsProjection
{
    internal readonly record struct Rectangle(double X, double Y, double Width, double Height);

    internal static string? LookAt(
        double eyeX, double eyeY, double eyeZ,
        double targetX, double targetY, double targetZ, float[] result)
    {
        double fx = targetX - eyeX, fy = targetY - eyeY, fz = targetZ - eyeZ;
        double length = Math.Sqrt(fx * fx + fy * fy + fz * fz);
        if (length < 1e-8) return "The camera position and target must differ.";
        fx /= length;
        fy /= length;
        fz /= length;
        double sx = -fz, sy = 0, sz = fx;
        double side = Math.Sqrt(sx * sx + sy * sy + sz * sz);
        if (side < 1e-6) return "The camera cannot look straight along the vertical axis.";
        sx /= side;
        sy /= side;
        sz /= side;
        double ux = sy * fz - sz * fy, uy = sz * fx - sx * fz, uz = sx * fy - sy * fx;
        Array.Clear(result, 0, 16);
        result[0] = (float)sx; result[1] = (float)ux; result[2] = (float)-fx;
        result[4] = (float)sy; result[5] = (float)uy; result[6] = (float)-fy;
        result[8] = (float)sz; result[9] = (float)uz; result[10] = (float)-fz;
        result[12] = (float)-(sx * eyeX + sy * eyeY + sz * eyeZ);
        result[13] = (float)-(ux * eyeX + uy * eyeY + uz * eyeZ);
        result[14] = (float)(fx * eyeX + fy * eyeY + fz * eyeZ);
        result[15] = 1;
        return null;
    }

    internal static Rectangle? Sprite(float[] view, string projection, double size, double fov,
        double x, double y, double z, double width, double height, double viewportWidth, double viewportHeight,
        double near = 0.1, double far = 100)
    {
        double px = view[0] * x + view[4] * y + view[8] * z + view[12];
        double py = view[1] * x + view[5] * y + view[9] * z + view[13];
        double pz = view[2] * x + view[6] * y + view[10] * z + view[14];
        double depth = -pz;
        if (depth < near || depth > far) return null;
        double aspect = viewportWidth / Math.Max(1, viewportHeight);
        double ndcX, ndcY, pixelsPerUnit;
        if (projection == "orthographic")
        {
            double halfHeight = size > 0 ? size : 5;
            ndcX = px / (halfHeight * aspect);
            ndcY = py / halfHeight;
            pixelsPerUnit = viewportHeight / (2 * halfHeight);
        }
        else
        {
            double focal = 1 / Math.Tan(((fov > 0 ? fov : 45) * Math.PI / 180) / 2);
            ndcX = focal / aspect * px / depth;
            ndcY = focal * py / depth;
            pixelsPerUnit = viewportHeight / 2 * focal / depth;
        }
        return new Rectangle((ndcX * 0.5 + 0.5) * viewportWidth,
            (0.5 - ndcY * 0.5) * viewportHeight, width * pixelsPerUnit, height * pixelsPerUnit);
    }

    internal static float[] Orthographic(double size, double aspect, double near, double far)
    {
        double halfHeight = size > 0 ? size : 5;
        float[] result = new float[16];
        result[0] = (float)(1 / (halfHeight * aspect));
        result[5] = (float)(1 / halfHeight);
        result[10] = (float)(-2 / (far - near));
        result[14] = (float)(-(far + near) / (far - near));
        result[15] = 1;
        return result;
    }
}
